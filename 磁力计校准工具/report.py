from __future__ import annotations

import html
import json
from datetime import datetime
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from calibration import CalibrationResult


def configure_chinese_font() -> None:
    matplotlib.rcParams["font.sans-serif"] = [
        "Microsoft YaHei", "SimHei", "Noto Sans CJK SC", "Arial Unicode MS", "DejaVu Sans"
    ]
    matplotlib.rcParams["axes.unicode_minus"] = False


configure_chinese_font()


def make_figure(raw: np.ndarray, result: CalibrationResult):
    corrected = result.corrected
    inliers = result.inliers
    if len(raw) > 5000:
        idx = np.linspace(0, len(raw) - 1, 5000).astype(int)
    else:
        idx = np.arange(len(raw))
    before = raw[idx]
    after = corrected[idx]
    good = inliers[idx]

    def equal_3d_axes(axis, points: np.ndarray) -> None:
        """Use the same numeric scale on X/Y/Z so a sphere looks spherical."""
        low = np.min(points, axis=0)
        high = np.max(points, axis=0)
        middle = (low + high) * 0.5
        radius = max(float(np.max(high - low)) * 0.525, 1.0)
        axis.set_xlim(middle[0] - radius, middle[0] + radius)
        axis.set_ylim(middle[1] - radius, middle[1] + radius)
        axis.set_zlim(middle[2] - radius, middle[2] + radius)
        axis.set_box_aspect((1, 1, 1))

    fig = plt.figure(figsize=(12, 8), constrained_layout=True)
    fig.suptitle("磁力计椭球校准—校准前后对比", fontsize=15, fontweight="bold")
    ax1 = fig.add_subplot(2, 2, 1, projection="3d")
    ax1.scatter(before[good, 0], before[good, 1], before[good, 2], s=3, alpha=0.45, c="#ef8354")
    if np.any(~good):
        ax1.scatter(before[~good, 0], before[~good, 1], before[~good, 2], s=5, alpha=0.5, c="#777777")
    ax1.scatter(*result.bias, marker="x", s=70, c="black", label="零偏")
    ax1.set_title("校准前（原始计数）")
    ax1.set(xlabel="X", ylabel="Y", zlabel="Z")
    equal_3d_axes(ax1, before[good])
    ax1.legend(loc="upper right", fontsize=8)

    ax2 = fig.add_subplot(2, 2, 2, projection="3d")
    ax2.scatter(after[good, 0], after[good, 1], after[good, 2], s=3, alpha=0.5, c="#2d7dd2")
    if np.any(~good):
        ax2.scatter(after[~good, 0], after[~good, 1], after[~good, 2], s=5, alpha=0.45, c="#777777")
    ax2.set_title("校准后（应接近球面）")
    ax2.set(xlabel="X", ylabel="Y", zlabel="Z")
    equal_3d_axes(ax2, after[good])

    ax3 = fig.add_subplot(2, 2, 3)
    colors = ("#ef8354", "#2d7dd2", "#41a657")
    labels = ("XY", "XZ", "YZ")
    pairs = ((0, 1), (0, 2), (1, 2))
    for (a, b), color, label in zip(pairs, colors, labels):
        ax3.scatter(after[good, a], after[good, b], s=2, alpha=0.24, color=color, label=label)
    ax3.set_aspect("equal", adjustable="datalim")
    ax3.grid(alpha=0.2)
    ax3.set_title("校准后三个投影面")
    ax3.set_xlabel("水平轴")
    ax3.set_ylabel("垂直轴")
    ax3.legend()

    ax4 = fig.add_subplot(2, 2, 4)
    before_r = np.linalg.norm(raw[inliers] - result.bias, axis=1)
    after_r = np.linalg.norm(corrected[inliers], axis=1)
    before_norm = before_r / max(np.mean(before_r), 1e-12)
    after_norm = after_r / max(np.mean(after_r), 1e-12)
    ax4.hist(before_norm, bins=45, alpha=0.55, color="#ef8354", label="校准前")
    ax4.hist(after_norm, bins=45, alpha=0.70, color="#2d7dd2", label="校准后")
    ax4.axvline(1.0, color="black", linewidth=1, linestyle="--")
    ax4.set_title("归一化磁场模长分布")
    ax4.set_xlabel("模长 / 平均模长")
    ax4.set_ylabel("样本数")
    ax4.legend()
    ax4.grid(alpha=0.2)
    return fig


def _metric_rows(result: CalibrationResult) -> list[tuple[str, str]]:
    m = result.metrics
    return [
        ("综合评分", f"{m['score']:.1f} / 100（{m['grade']} 级，{m['verdict']}）"),
        ("样本 / 内点", f"{m['samples']} / {m['inliers']}"),
        ("离群点比例", f"{m['outlier_ratio'] * 100:.2f}%"),
        ("校准前模长 CV", f"{m['before_cv'] * 100:.3f}%"),
        ("校准后模长 CV", f"{m['after_cv'] * 100:.3f}%"),
        ("一致性改善倍数", f"{m['improvement']:.2f}×"),
        ("球面覆盖率", f"{m['coverage'] * 100:.1f}%"),
        ("方向均衡度", f"{m['direction_balance'] * 100:.1f}%"),
        ("软铁矩阵条件数", f"{m['matrix_condition']:.3f}"),
        ("校准后目标模长", f"{m['target_radius']:.3f} 原始计数"),
    ]


def export_all(output_dir: Path, source: Path, column_names: tuple[str, str, str], raw: np.ndarray, result: CalibrationResult) -> dict[str, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    plot_path = output_dir / "校准图.png"
    report_path = output_dir / "质量报告.html"
    text_path = output_dir / "质量报告.txt"
    code_path = output_dir / "gy86_校准参数.txt"
    json_path = output_dir / "校准结果.json"

    fig = make_figure(raw, result)
    fig.savefig(plot_path, dpi=180, bbox_inches="tight", facecolor="white")
    plt.close(fig)

    rows = _metric_rows(result)
    warnings_html = "".join(f"<li>{html.escape(w)}</li>" for w in result.metrics["warnings"])
    table_html = "".join(f"<tr><th>{html.escape(k)}</th><td>{html.escape(v)}</td></tr>" for k, v in rows)
    now = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    report_html = f"""<!doctype html><html lang="zh-CN"><head><meta charset="utf-8">
<title>磁力计椭球校准质量报告</title><style>
body{{font-family:'Microsoft YaHei',sans-serif;max-width:1040px;margin:32px auto;color:#1f2937;line-height:1.65;padding:0 20px}}
h1{{color:#12355b}} .hero{{background:#eef6ff;border-left:6px solid #2d7dd2;padding:14px 20px;border-radius:6px}}
table{{border-collapse:collapse;width:100%;margin:18px 0}} th,td{{border:1px solid #d7dee8;padding:9px 12px;text-align:left}} th{{width:34%;background:#f5f7fa}}
pre{{background:#111827;color:#e5e7eb;padding:18px;border-radius:8px;overflow:auto}} img{{max-width:100%;border:1px solid #d7dee8;border-radius:8px}}
.muted{{color:#667085}} li{{margin:6px 0}}</style></head><body>
<h1>磁力计椭球校准质量报告</h1>
<div class="hero"><strong>{result.metrics['grade']} 级 · {result.metrics['score']:.1f} 分 · {result.metrics['verdict']}</strong><br>
<span class="muted">数据源：{html.escape(str(source))}<br>列：{html.escape(' / '.join(column_names))}<br>生成时间：{now}</span></div>
<h2>质量指标</h2><table>{table_html}</table>
<h2>诊断与建议</h2><ul>{warnings_html}</ul>
<h2>校准图</h2><img src="%E6%A0%A1%E5%87%86%E5%9B%BE.png" alt="校准图">
<h2>可粘贴到 gy86.c 的代码</h2><pre>{html.escape(result.c_code)}</pre>
<p class="muted">注：参数仅对采集时的传感器、安装位置和附近磁环境有效。更换结构、电机或大电流布线后应重新校准。</p>
</body></html>"""
    report_path.write_text(report_html, encoding="utf-8")

    text_lines = ["磁力计椭球校准质量报告", "=" * 48, f"数据源: {source}", f"数据列: {' / '.join(column_names)}", f"生成时间: {now}", ""]
    text_lines.extend(f"{k}: {v}" for k, v in rows)
    text_lines.extend(["", "诊断与建议:"] + [f"- {w}" for w in result.metrics["warnings"]])
    text_lines.extend(["", "gy86.c 参数:", result.c_code, ""])
    text_path.write_text("\n".join(text_lines), encoding="utf-8-sig")
    code_path.write_text(result.c_code + "\n", encoding="utf-8-sig")

    payload = {
        "source": str(source), "columns": list(column_names), "generated_at": now,
        "bias": result.bias.tolist(), "matrix": result.matrix.tolist(),
        "metrics": {**result.metrics, "axis_span": result.metrics["axis_span"].tolist()},
    }
    json_path.write_text(json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8")
    return {"plot": plot_path, "report": report_path, "text": text_path, "code": code_path, "json": json_path}
