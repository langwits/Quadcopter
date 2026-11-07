from __future__ import annotations

from dataclasses import dataclass
from typing import Any

import numpy as np


@dataclass
class CalibrationResult:
    bias: np.ndarray
    matrix: np.ndarray
    corrected: np.ndarray
    inliers: np.ndarray
    metrics: dict[str, Any]
    c_code: str


def _fit_once(points: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Algebraic ellipsoid fit, normalized to improve numerical stability."""
    origin = np.median(points, axis=0)
    scale = float(np.median(np.linalg.norm(points - origin, axis=1)))
    if not np.isfinite(scale) or scale <= 1e-9:
        raise ValueError("数据几乎没有变化，无法拟合椭球。")

    p = (points - origin) / scale
    x, y, z = p.T
    design = np.column_stack(
        (x * x, y * y, z * z, 2 * x * y, 2 * x * z, 2 * y * z, x, y, z)
    )
    coef, *_ = np.linalg.lstsq(design, np.ones(len(p)), rcond=None)
    q = np.array(
        [
            [coef[0], coef[3], coef[4]],
            [coef[3], coef[1], coef[5]],
            [coef[4], coef[5], coef[2]],
        ],
        dtype=float,
    )
    q = (q + q.T) * 0.5
    linear = coef[6:9]

    eig = np.linalg.eigvalsh(q)
    if np.all(eig < 0):
        q = -q
        linear = -linear
        # Right-hand constant also changes sign.
        constant = -1.0
    else:
        constant = 1.0
    if np.min(np.linalg.eigvalsh(q)) <= 1e-9:
        raise ValueError("拟合结果不是有效椭球，请在更多方向上转动传感器后重新采集。")

    center_n = -0.5 * np.linalg.solve(q, linear)
    radius_term = float(center_n @ q @ center_n + constant)
    if radius_term <= 1e-9:
        raise ValueError("椭球尺度异常，请检查 CSV 列选择是否正确。")

    shape_n = q / radius_term
    bias = origin + scale * center_n
    shape = shape_n / (scale * scale)
    return bias, (shape + shape.T) * 0.5


def _sqrt_spd(matrix: np.ndarray) -> np.ndarray:
    values, vectors = np.linalg.eigh(matrix)
    if np.min(values) <= 0:
        raise ValueError("软铁矩阵不是正定矩阵。")
    return (vectors * np.sqrt(values)) @ vectors.T


def _coverage_score(unit_vectors: np.ndarray, bins: int = 80) -> float:
    """Nearest Fibonacci-sphere bin occupancy, from 0 to 1."""
    i = np.arange(bins, dtype=float)
    golden = np.pi * (3.0 - np.sqrt(5.0))
    z = 1.0 - 2.0 * (i + 0.5) / bins
    r = np.sqrt(np.maximum(0.0, 1.0 - z * z))
    refs = np.column_stack((r * np.cos(i * golden), r * np.sin(i * golden), z))
    occupied = np.unique(np.argmax(unit_vectors @ refs.T, axis=1)).size
    return float(occupied / bins)


def format_c_code(bias: np.ndarray, matrix: np.ndarray) -> str:
    b = ",\n    ".join(f"{v:.7f}f" for v in bias)
    rows = ",\n".join(
        "    {" + ", ".join(f"{v:.7f}f" for v in row) + "}" for row in matrix
    )
    return (
        "// 磁力计椭球校准参数（由工具自动生成）\n"
        "// 应用方式: calibrated = s_mag_mat * (raw - s_mag_bias)\n"
        "static const float s_mag_bias[3] = {\n"
        f"    {b}\n"
        "};\n\n"
        "static const float s_mag_mat[3][3] = {\n"
        f"{rows}\n"
        "};"
    )


def calibrate(points: np.ndarray) -> CalibrationResult:
    points = np.asarray(points, dtype=float)
    if points.ndim != 2 or points.shape[1] != 3:
        raise ValueError("校准数据必须是 N×3 数组。")
    finite = np.all(np.isfinite(points), axis=1)
    points = points[finite]
    if len(points) < 60:
        raise ValueError(f"有效样本仅 {len(points)} 个，至少需要 60 个，建议采集 500 个以上。")

    # Exact duplicate rows can dominate a least-squares fit when logging pauses.
    unique, unique_idx = np.unique(points, axis=0, return_index=True)
    if len(unique) >= 60:
        fit_points = unique[np.argsort(unique_idx)]
    else:
        fit_points = points

    mask = np.ones(len(fit_points), dtype=bool)
    bias = np.zeros(3)
    shape = np.eye(3)
    for _ in range(5):
        bias, shape = _fit_once(fit_points[mask])
        radial = np.sqrt(
            np.maximum(0.0, np.einsum("ni,ij,nj->n", fit_points - bias, shape, fit_points - bias))
        )
        residual = np.abs(radial - 1.0)
        med = float(np.median(residual[mask]))
        mad = float(np.median(np.abs(residual[mask] - med)))
        threshold = max(0.035, med + 4.5 * 1.4826 * max(mad, 1e-6))
        new_mask = residual <= min(threshold, 0.30)
        if np.count_nonzero(new_mask) < max(60, int(len(fit_points) * 0.55)):
            break
        if np.array_equal(new_mask, mask):
            mask = new_mask
            break
        mask = new_mask

    # Fit one final time on the robust inliers.
    bias, shape = _fit_once(fit_points[mask])
    target_radius = float(np.linalg.det(shape) ** (-1.0 / 6.0))
    matrix = _sqrt_spd(shape) * target_radius
    corrected = (points - bias) @ matrix.T
    radii = np.linalg.norm(corrected, axis=1)

    fit_corrected = (fit_points - bias) @ matrix.T
    fit_radii = np.linalg.norm(fit_corrected, axis=1)
    median_r = float(np.median(fit_radii[mask]))
    radial_error = np.abs(fit_radii - median_r) / max(median_r, 1e-9)
    final_inliers_fit = radial_error <= max(0.08, float(np.quantile(radial_error[mask], 0.995)))

    # Mark inliers in the original array using the same radial criterion.
    original_error = np.abs(radii - median_r) / max(median_r, 1e-9)
    inliers = original_error <= max(0.08, float(np.quantile(radial_error[mask], 0.995)))
    good = corrected[inliers]
    good_r = np.linalg.norm(good, axis=1)
    unit = good / np.maximum(good_r[:, None], 1e-12)
    direction_cov = np.cov(unit, rowvar=False)
    direction_eigs = np.linalg.eigvalsh(direction_cov)
    balance = float(np.clip(np.min(direction_eigs) / max(np.max(direction_eigs), 1e-12), 0, 1))
    coverage = _coverage_score(unit)

    centered_before = points[inliers] - bias
    before_r = np.linalg.norm(centered_before, axis=1)
    before_cv = float(np.std(before_r) / max(np.mean(before_r), 1e-12))
    after_cv = float(np.std(good_r) / max(np.mean(good_r), 1e-12))
    spans = np.ptp(good, axis=0) / max(2.0 * np.mean(good_r), 1e-12)
    outlier_ratio = 1.0 - float(np.mean(inliers))
    cond = float(np.linalg.cond(matrix))

    radial_score = float(np.clip(1.0 - after_cv / 0.08, 0, 1))
    retention_score = float(np.clip(1.0 - outlier_ratio / 0.30, 0, 1))
    sample_score = float(np.clip(len(points) / 600.0, 0, 1))
    score = 100.0 * (
        0.38 * radial_score
        + 0.27 * coverage
        + 0.15 * balance
        + 0.10 * retention_score
        + 0.10 * sample_score
    )
    grade = "A" if score >= 85 else "B" if score >= 72 else "C" if score >= 58 else "D"

    warnings: list[str] = []
    if len(points) < 300:
        warnings.append("样本数偏少；建议采集 500～3000 个点。")
    if coverage < 0.55:
        warnings.append("球面方向覆盖不足；请绕三个轴慢速转动，尽量覆盖所有姿态。")
    if balance < 0.35 or float(np.min(spans)) < 0.65:
        warnings.append("某些轴向激励不足，软铁矩阵可能不稳定。")
    if after_cv > 0.06:
        warnings.append("校准后模长波动仍较大，环境中可能存在时变磁干扰。")
    if outlier_ratio > 0.15:
        warnings.append("离群点比例较高，请检查丢包、饱和或采集期间的金属物体移动。")
    if cond > 3.0:
        warnings.append("软铁畸变较大（矩阵条件数 > 3），建议远离电机和铁磁材料复测。")
    if not warnings:
        warnings.append("未发现明显质量风险，参数可用于当前传感器与安装环境。")

    verdict = "建议使用" if grade in ("A", "B") and after_cv <= 0.07 else "谨慎使用" if grade == "C" else "建议重新采集"
    metrics: dict[str, Any] = {
        "samples": int(len(points)),
        "unique_samples": int(len(fit_points)),
        "inliers": int(np.count_nonzero(inliers)),
        "outlier_ratio": outlier_ratio,
        "target_radius": target_radius,
        "before_cv": before_cv,
        "after_cv": after_cv,
        "improvement": before_cv / max(after_cv, 1e-12),
        "coverage": coverage,
        "direction_balance": balance,
        "axis_span": spans,
        "matrix_condition": cond,
        "score": float(score),
        "grade": grade,
        "verdict": verdict,
        "warnings": warnings,
        "fit_inliers": int(np.count_nonzero(final_inliers_fit)),
    }
    return CalibrationResult(bias, matrix, corrected, inliers, metrics, format_c_code(bias, matrix))
