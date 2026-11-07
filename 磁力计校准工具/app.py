from __future__ import annotations

import os
import sys
import traceback
from pathlib import Path

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
    import numpy as np
    from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
except ImportError as exc:
    import tkinter as tk
    from tkinter import messagebox
    root = tk.Tk(); root.withdraw()
    messagebox.showerror("缺少依赖", f"无法启动磁力计校准工具：{exc}\n\n请双击“安装依赖.bat”后重试。")
    raise SystemExit(1)

from calibration import CalibrationResult, calibrate
from csv_loader import CsvData, load_csv, selected_points
from report import export_all, make_figure


class App(tk.Tk):
    BG = "#f2f5f8"
    NAVY = "#12355b"
    BLUE = "#2d7dd2"

    def __init__(self):
        super().__init__()
        self.title("磁力计椭球校准工具 · GY-86 / HMC5883L")
        self.geometry("1240x820")
        self.minsize(1060, 700)
        self.configure(bg=self.BG)
        self.data: CsvData | None = None
        self.result: CalibrationResult | None = None
        self.output_paths: dict[str, Path] = {}
        self.canvas = None
        self._build_styles()
        self._build_ui()
        if len(sys.argv) > 1 and Path(sys.argv[1]).suffix.lower() == ".csv":
            self.after(150, lambda: self.load_path(Path(sys.argv[1])))

    def _build_styles(self):
        style = ttk.Style(self)
        style.theme_use("clam")
        style.configure("TFrame", background=self.BG)
        style.configure("Card.TFrame", background="white")
        style.configure("TLabel", background=self.BG, foreground="#27364a", font=("Microsoft YaHei UI", 10))
        style.configure("Card.TLabel", background="white", foreground="#27364a", font=("Microsoft YaHei UI", 10))
        style.configure("Title.TLabel", background=self.NAVY, foreground="white", font=("Microsoft YaHei UI", 18, "bold"))
        style.configure("Sub.TLabel", background=self.NAVY, foreground="#dce9f7", font=("Microsoft YaHei UI", 9))
        style.configure("Metric.TLabel", background="white", foreground=self.NAVY, font=("Microsoft YaHei UI", 15, "bold"))
        style.configure("TButton", font=("Microsoft YaHei UI", 10), padding=(12, 7))
        style.configure("Accent.TButton", background=self.BLUE, foreground="white")
        style.map("Accent.TButton", background=[("active", "#2469ad")])

    def _build_ui(self):
        header = tk.Frame(self, bg=self.NAVY, height=76)
        header.pack(fill="x")
        header.pack_propagate(False)
        ttk.Label(header, text="磁力计椭球校准工具", style="Title.TLabel").pack(anchor="w", padx=24, pady=(12, 0))
        ttk.Label(header, text="选择匿名上位机 CSV → 自动拟合 → 复制 gy86.c 参数 → 输出校准图与质量报告", style="Sub.TLabel").pack(anchor="w", padx=25)

        controls = ttk.Frame(self, style="Card.TFrame", padding=12)
        controls.pack(fill="x", padx=16, pady=(14, 8))
        ttk.Button(controls, text="选择 CSV 并自动校准", style="Accent.TButton", command=self.choose_file).pack(side="left")
        self.file_var = tk.StringVar(value="尚未选择数据文件")
        ttk.Label(controls, textvariable=self.file_var, style="Card.TLabel").pack(side="left", padx=14, fill="x", expand=True)
        self.open_btn = ttk.Button(controls, text="打开结果文件夹", command=self.open_output, state="disabled")
        self.open_btn.pack(side="right")

        select = ttk.Frame(self, style="Card.TFrame", padding=(12, 8))
        select.pack(fill="x", padx=16, pady=(0, 8))
        ttk.Label(select, text="数据列：", style="Card.TLabel").pack(side="left")
        self.combo_vars = [tk.StringVar() for _ in range(3)]
        self.combos = []
        for axis, var in zip("XYZ", self.combo_vars):
            ttk.Label(select, text=axis, style="Card.TLabel").pack(side="left", padx=(10, 3))
            combo = ttk.Combobox(select, textvariable=var, state="readonly", width=20)
            combo.pack(side="left")
            self.combos.append(combo)
        ttk.Button(select, text="按当前列重新计算", command=self.recalculate).pack(side="left", padx=12)
        self.detect_var = tk.StringVar(value="工具会自动识别分隔符、编码和磁力计三轴列")
        ttk.Label(select, textvariable=self.detect_var, style="Card.TLabel", foreground="#667085").pack(side="left", padx=5, fill="x", expand=True)

        body = ttk.Panedwindow(self, orient="horizontal")
        body.pack(fill="both", expand=True, padx=16, pady=(0, 10))
        left = ttk.Frame(body, style="Card.TFrame", padding=12)
        right = ttk.Frame(body, style="Card.TFrame", padding=8)
        body.add(left, weight=2)
        body.add(right, weight=3)

        metric_box = ttk.Frame(left, style="Card.TFrame")
        metric_box.pack(fill="x")
        self.metric_vars = {key: tk.StringVar(value="--") for key in ("grade", "samples", "cv", "coverage")}
        for title, key in (("质量等级", "grade"), ("有效样本", "samples"), ("校准后 CV", "cv"), ("球面覆盖", "coverage")):
            cell = ttk.Frame(metric_box, style="Card.TFrame", padding=8)
            cell.pack(side="left", fill="x", expand=True)
            ttk.Label(cell, text=title, style="Card.TLabel", foreground="#667085").pack()
            ttk.Label(cell, textvariable=self.metric_vars[key], style="Metric.TLabel").pack()

        ttk.Separator(left).pack(fill="x", pady=8)
        code_head = ttk.Frame(left, style="Card.TFrame")
        code_head.pack(fill="x")
        ttk.Label(code_head, text="可直接粘贴到 gy86.c", style="Card.TLabel", font=("Microsoft YaHei UI", 11, "bold")).pack(side="left")
        self.copy_btn = ttk.Button(code_head, text="复制参数", command=self.copy_code, state="disabled")
        self.copy_btn.pack(side="right")
        self.code = tk.Text(left, height=18, wrap="none", font=("Consolas", 10), bg="#111827", fg="#e5e7eb", insertbackground="white", relief="flat", padx=10, pady=10)
        self.code.pack(fill="both", expand=True, pady=(8, 8))
        self.code.insert("1.0", "// 选择 CSV 后，此处将自动生成 s_mag_bias 和 s_mag_mat")
        self.code.configure(state="disabled")
        self.status_var = tk.StringVar(value="就绪")
        ttk.Label(left, textvariable=self.status_var, style="Card.TLabel", foreground="#52677d", wraplength=470).pack(anchor="w")

        self.plot_host = ttk.Frame(right, style="Card.TFrame")
        self.plot_host.pack(fill="both", expand=True)
        self.placeholder = ttk.Label(self.plot_host, text="校准图将显示在这里\n\n采集时请远离电机、磁铁和大电流导线，\n绕 X / Y / Z 三轴慢速转动 1～2 分钟。", style="Card.TLabel", justify="center", font=("Microsoft YaHei UI", 12))
        self.placeholder.pack(expand=True)

    def choose_file(self):
        path = filedialog.askopenfilename(title="选择匿名上位机导出的 CSV", filetypes=[("CSV 文件", "*.csv"), ("文本数据", "*.txt;*.log"), ("所有文件", "*.*")])
        if path:
            self.load_path(Path(path))

    def load_path(self, path: Path):
        self.status_var.set("正在解析 CSV 并自动识别三轴列…")
        self.update_idletasks()
        try:
            self.data = load_csv(path)
            names = [f"{i + 1}: {self.data.headers[i]}" for i in self.data.valid_columns]
            for combo in self.combos:
                combo["values"] = names
            for var, idx in zip(self.combo_vars, self.data.suggested):
                var.set(f"{idx + 1}: {self.data.headers[idx]}")
            self.file_var.set(str(path))
            self.detect_var.set(f"{self.data.detection_note}；{self.data.encoding} / {self.data.delimiter_name}")
            self.recalculate()
        except Exception as exc:
            self._show_error("导入失败", exc)

    def _selected_indices(self) -> tuple[int, int, int]:
        indices = tuple(int(var.get().split(":", 1)[0]) - 1 for var in self.combo_vars)
        if len(set(indices)) != 3:
            raise ValueError("X、Y、Z 必须选择三个不同的列。")
        return indices

    def recalculate(self):
        if self.data is None:
            messagebox.showinfo("提示", "请先选择 CSV 文件。")
            return
        self.status_var.set("正在进行稳健椭球拟合、质量评估和报告生成…")
        self.update_idletasks()
        try:
            indices = self._selected_indices()
            raw = selected_points(self.data, indices)
            self.result = calibrate(raw)
            column_names = tuple(self.data.headers[i] for i in indices)
            out = self.data.path.parent / f"{self.data.path.stem}_磁力计校准结果"
            self.output_paths = export_all(out, self.data.path, column_names, raw, self.result)
            self._display_result(raw)
            self.status_var.set(f"已完成：{self.result.metrics['verdict']}。图和报告已保存至 {out}")
            self.open_btn.configure(state="normal")
            self.copy_btn.configure(state="normal")
        except Exception as exc:
            self._show_error("校准失败", exc)

    def _display_result(self, raw: np.ndarray):
        assert self.result is not None
        m = self.result.metrics
        self.metric_vars["grade"].set(f"{m['grade']} · {m['score']:.1f}")
        self.metric_vars["samples"].set(f"{m['inliers']} / {m['samples']}")
        self.metric_vars["cv"].set(f"{m['after_cv'] * 100:.2f}%")
        self.metric_vars["coverage"].set(f"{m['coverage'] * 100:.0f}%")
        self.code.configure(state="normal")
        self.code.delete("1.0", "end")
        self.code.insert("1.0", self.result.c_code)
        self.code.configure(state="disabled")

        if self.canvas is not None:
            self.canvas.get_tk_widget().destroy()
        if self.placeholder.winfo_exists():
            self.placeholder.pack_forget()
        fig = make_figure(raw, self.result)
        self.canvas = FigureCanvasTkAgg(fig, master=self.plot_host)
        self.canvas.draw()
        self.canvas.get_tk_widget().pack(fill="both", expand=True)

    def copy_code(self):
        if self.result is None:
            return
        self.clipboard_clear()
        self.clipboard_append(self.result.c_code)
        self.update()
        self.status_var.set("已复制 s_mag_bias 和 s_mag_mat，可直接替换 gy86.c 中的同名定义。")

    def open_output(self):
        if not self.output_paths:
            return
        folder = self.output_paths["report"].parent
        try:
            os.startfile(folder)  # type: ignore[attr-defined]
        except OSError as exc:
            messagebox.showerror("打开失败", str(exc))

    def _show_error(self, title: str, exc: Exception):
        self.status_var.set(f"{title}：{exc}")
        messagebox.showerror(title, f"{exc}\n\n如果表头无法自动识别，请检查 CSV 是否包含磁力计 X/Y/Z 原始计数。")
        traceback.print_exc()


if __name__ == "__main__":
    App().mainloop()
