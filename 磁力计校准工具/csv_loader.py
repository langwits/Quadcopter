from __future__ import annotations

import csv
import itertools
import re
from dataclasses import dataclass
from pathlib import Path

import numpy as np


@dataclass
class CsvData:
    path: Path
    headers: list[str]
    values: np.ndarray
    valid_columns: list[int]
    suggested: tuple[int, int, int]
    detection_note: str
    encoding: str
    delimiter_name: str


def _decode(raw: bytes) -> tuple[str, str]:
    for encoding in ("utf-8-sig", "gb18030", "utf-16", "utf-16-le", "utf-16-be"):
        try:
            text = raw.decode(encoding)
            if "\x00" not in text[:1000]:
                return text, encoding
        except UnicodeDecodeError:
            pass
    return raw.decode("latin-1", errors="replace"), "latin-1"


def _to_float(value: str) -> float:
    value = value.strip().strip('"').replace("\u2212", "-")
    if not value:
        return np.nan
    # Allow decimal commas when the file itself is semicolon/tab delimited.
    if value.count(",") == 1 and "." not in value:
        value = value.replace(",", ".")
    value = re.sub(r"(?<=\d)\s+(?=\d)", "", value)
    try:
        return float(value)
    except ValueError:
        match = re.fullmatch(r"\s*([-+]?\d+(?:\.\d+)?(?:[eE][-+]?\d+)?)\s*[^\d]*", value)
        return float(match.group(1)) if match else np.nan


def _choose_delimiter(lines: list[str]) -> str:
    best = (float("-inf"), ",")
    for delimiter in (",", "\t", ";", "|"):
        rows = list(csv.reader(lines[: min(150, len(lines))], delimiter=delimiter))
        widths = [len(row) for row in rows if len(row) >= 3]
        if not widths:
            continue
        mode = max(set(widths), key=widths.count)
        consistent = sum(width == mode for width in widths)
        numeric = sum(sum(np.isfinite(_to_float(cell)) for cell in row) >= 3 for row in rows)
        score = consistent * 2 + numeric * 4 + min(mode, 20)
        if score > best[0]:
            best = (score, delimiter)
    return best[1]


def _normalize_header(name: str) -> str:
    # \u4e00-\u9fff is the common CJK range; using escapes avoids editor/font confusion.
    return re.sub(r"[^a-z0-9\u4e00-\u9fff]", "", name.lower())


def _axis_from_header(name: str) -> tuple[str, str] | None:
    n = _normalize_header(name)
    aliases = {
        "mx": ("mag", "x"), "my": ("mag", "y"), "mz": ("mag", "z"),
        "hx": ("mag", "x"), "hy": ("mag", "y"), "hz": ("mag", "z"),
        "magx": ("mag", "x"), "magy": ("mag", "y"), "magz": ("mag", "z"),
        "磁力计x": ("mag", "x"), "磁力计y": ("mag", "y"), "磁力计z": ("mag", "z"),
        "地磁x": ("mag", "x"), "地磁y": ("mag", "y"), "地磁z": ("mag", "z"),
    }
    if n in aliases:
        return aliases[n]
    mag_tokens = ("mag", "magn", "magnetic", "hmc", "qmc", "ak89", "compass", "磁", "罗盘")
    if any(token in n for token in mag_tokens):
        if n.endswith("x") or n.endswith("0") or "xaxis" in n:
            return "mag", "x"
        if n.endswith("y") or n.endswith("1") or "yaxis" in n:
            return "mag", "y"
        if n.endswith("z") or n.endswith("2") or "zaxis" in n:
            return "mag", "z"
    return None


def _quick_score(values: np.ndarray, triple: tuple[int, int, int]) -> float:
    p = values[:, triple]
    p = p[np.all(np.isfinite(p), axis=1)]
    if len(p) < 40:
        return -1e9
    if len(p) > 4000:
        p = p[np.linspace(0, len(p) - 1, 4000).astype(int)]
    spans = np.ptp(p, axis=0)
    if np.min(spans) <= 1e-8:
        return -1e9
    centered = p - np.median(p, axis=0)
    cov = np.cov(centered, rowvar=False)
    eig = np.linalg.eigvalsh(cov)
    if np.min(eig) <= 1e-12:
        return -1e9
    whitening = (np.linalg.eigh(cov)[1] * (1.0 / np.sqrt(eig))) @ np.linalg.eigh(cov)[1].T
    radius = np.linalg.norm(centered @ whitening.T, axis=1)
    cv = float(np.std(radius) / max(np.mean(radius), 1e-12))
    balance = float(np.min(eig) / np.max(eig))
    dynamic = float(np.median(spans))
    return -4.0 * cv + 0.25 * min(balance, 1.0) + 0.02 * np.log1p(dynamic)


def _suggest(headers: list[str], values: np.ndarray, valid: list[int]) -> tuple[tuple[int, int, int], str]:
    axes: dict[str, int] = {}
    for idx in valid:
        tagged = _axis_from_header(headers[idx])
        if tagged and tagged[0] == "mag":
            axes.setdefault(tagged[1], idx)
    if all(axis in axes for axis in "xyz"):
        return (axes["x"], axes["y"], axes["z"]), "已通过表头自动识别 MAG_X / MAG_Y / MAG_Z"

    normalized = [_normalize_header(h) for h in headers]
    generic = all(re.fullmatch(r"(?:column|col|ch|data|通道)?\d+", n) or not n for n in normalized)
    candidates: set[tuple[int, int, int]] = set()
    for start in range(len(valid) - 2):
        triple = tuple(valid[start : start + 3])
        if triple[1] == triple[0] + 1 and triple[2] == triple[1] + 1:
            candidates.add(triple)
    if len(valid) >= 3:
        candidates.add(tuple(valid[-3:]))
        candidates.add(tuple(valid[:3]))
    # Also recognize arbitrary groups that share a stem and X/Y/Z suffix.
    for combo in itertools.combinations(valid, 3):
        names = [normalized[i] for i in combo]
        if {n[-1:] for n in names} == {"x", "y", "z"}:
            ordered = tuple(combo[[n[-1:] for n in names].index(axis)] for axis in "xyz")
            candidates.add(ordered)

    if not candidates:
        raise ValueError("找不到 3 个可用数值列。")
    scored = sorted(((_quick_score(values, triple), triple) for triple in candidates), reverse=True)
    best = scored[0][1]
    if generic and len(valid) in (9, 10):
        # 匿名 V7 无表头传感器导出的典型顺序：ACC, GYR, MAG。
        last = tuple(valid[-3:])
        if _quick_score(values, last) > -1e8:
            best = last
    return best, "表头未明确标注磁力计，已根据匿名通道顺序与椭球特征自动推断"


def load_csv(path: str | Path) -> CsvData:
    path = Path(path)
    raw = path.read_bytes()
    text, encoding = _decode(raw)
    lines = [line for line in text.splitlines() if line.strip()]
    if len(lines) < 3:
        raise ValueError("CSV 内容太少。")
    delimiter = _choose_delimiter(lines)
    rows = list(csv.reader(lines, delimiter=delimiter))

    start = None
    width = 0
    for i, row in enumerate(rows):
        numeric = sum(np.isfinite(_to_float(cell)) for cell in row)
        if numeric >= 3:
            future = rows[i : min(i + 4, len(rows))]
            matching = sum(sum(np.isfinite(_to_float(c)) for c in r) >= 3 for r in future)
            if matching >= min(3, len(future)):
                start, width = i, len(row)
                break
    if start is None:
        raise ValueError("未找到至少 3 列的连续数值数据。")

    header_row = None
    for i in range(start - 1, max(-1, start - 8), -1):
        if len(rows[i]) == width:
            header_row = rows[i]
            break
    if header_row is None or sum(np.isfinite(_to_float(x)) for x in header_row) >= width * 0.7:
        headers = [f"Column {i + 1}" for i in range(width)]
    else:
        headers = [(cell.strip() or f"Column {i + 1}") for i, cell in enumerate(header_row)]

    parsed: list[list[float]] = []
    for row in rows[start:]:
        padded = (row + [""] * width)[:width]
        nums = [_to_float(cell) for cell in padded]
        if sum(np.isfinite(nums)) >= 3:
            parsed.append(nums)
    values = np.asarray(parsed, dtype=float)
    if values.shape[0] < 10:
        raise ValueError("可解析的数据行太少。")

    required = max(20, int(values.shape[0] * 0.35))
    valid = [i for i in range(width) if np.count_nonzero(np.isfinite(values[:, i])) >= required]
    if len(valid) < 3:
        raise ValueError("没有足够的完整数值列。")
    suggested, note = _suggest(headers, values, valid)
    names = {",": "逗号", "\t": "Tab", ";": "分号", "|": "竖线"}
    return CsvData(path, headers, values, valid, suggested, note, encoding, names[delimiter])


def selected_points(data: CsvData, columns: tuple[int, int, int]) -> np.ndarray:
    points = data.values[:, columns]
    return points[np.all(np.isfinite(points), axis=1)]
