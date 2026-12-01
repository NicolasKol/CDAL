"""Patch day progress: a small window that shows where patch day is while it runs.

patch-day.ps1 starts it (-NoProgressWindow skips that). It reads three files in %LOCALAPPDATA%\\CDAL:
patch-day-plan.json, the checklist of the whole patch (patch day's own steps and the ones finished by hand,
set with `--plan "Title=state: detail"`), patch-day-step.json, the step patch-day.ps1 is on (written by its
Say), and patch-day-progress.json, the
resolver's status (`cdal_tools resolve --progress-file`): how many IDs are done, how many resolved and failed,
each failure with its reason, and the last IDs it resolved. It only reads them and changes nothing, so
closing it never affects patch day. Run it by hand with `pythonw tools\\patch-progress.pyw`.
"""

from __future__ import annotations

import json
import os
import time
import tkinter as tk
from pathlib import Path
from tkinter import ttk

HERE = Path(os.environ.get("LOCALAPPDATA", ".")) / "CDAL"
STEP = HERE / "patch-day-step.json"
PROGRESS = HERE / "patch-day-progress.json"
PLAN = HERE / "patch-day-plan.json"
MARK = {"done": "[x]", "running": "[>]", "todo": "[ ]", "failed": "[!]", "skipped": "[-]"}
STATES = tuple(MARK)


def write(path: Path, doc: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(doc, ensure_ascii=False), encoding="utf-8")
    os.replace(tmp, path)


def set_plan(args: list[str]) -> None:
    """`patch-progress.pyw --plan "Title=state[: detail]" ...` sets steps of the checklist (adding new ones at the
    end), `--step "text"` the line at the top, `--reset` starts an empty checklist. Patch day and a maintainer
    finishing its work by hand both use it, so the window shows the whole patch, not only the script's part."""
    plan = (read(PLAN) or {}) if "--reset" not in args else {}
    items = plan.setdefault("items", [])
    last = None
    it = iter(args)
    for a in it:
        if a == "--plan":
            title, _, rest = next(it).partition("=")
            state, _, detail = rest.partition(":")
            state = state.strip() or "todo"
            if state not in STATES:
                raise SystemExit(f"state must be one of {', '.join(STATES)}")
            hit = next((i for i in items if i["title"] == title.strip()), None)
            if hit is None:
                hit = {"title": title.strip()}
                items.append(hit)
            if state == "running" and hit.get("state") != "running":
                hit["since"] = int(time.time())
            hit["state"], hit["detail"] = state, detail.strip()
            last = hit
        elif a == "--log":
            # --log PATH after --plan: the file that step writes its output to, shown live while it runs.
            path = next(it)
            if last is not None:
                last["log"] = path
        elif a == "--step":
            step = read(STEP) or {}
            write(STEP, {**step, "step": next(it), "state": "running", "at": int(time.time())})
    write(PLAN, plan)


def read(path: Path) -> dict | None:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def tail_lines(path, n: int) -> list[str]:
    """The last n lines of a step's log, read from its last 64 KB."""
    if not path:
        return []
    try:
        with open(path, "rb") as f:
            f.seek(0, 2)
            size = f.tell()
            f.seek(max(0, size - 65536))
            raw = f.read()
    except OSError:
        return []
    for enc in ("utf-8", "utf-16"):
        try:
            text = raw.decode(enc)
            break
        except UnicodeDecodeError:
            continue
    else:
        text = raw.decode("utf-8", "replace")
    return [l for l in text.replace("\r", "").split("\n") if l.strip()][-n:]


def mmss(s) -> str:
    if s is None:
        return "?"
    s = int(s)
    return f"{s // 3600}:{s // 60 % 60:02d}:{s % 60:02d}" if s >= 3600 else f"{s // 60}:{s % 60:02d}"


class App:
    def __init__(self, root: tk.Tk):
        self.root = root
        root.title("CDAL patch day")
        root.geometry("900x620")
        root.minsize(600, 400)
        pad = {"padx": 10, "pady": 4}
        self.step = tk.StringVar(value="Waiting for patch day...")
        self.counts = tk.StringVar()
        self.timing = tk.StringVar()
        ttk.Label(root, textvariable=self.step, font=("Segoe UI", 12, "bold"), wraplength=860).pack(anchor="w", **pad)
        self.bar = ttk.Progressbar(root, maximum=100)
        self.bar.pack(fill="x", **pad)
        row = ttk.Frame(root)
        row.pack(fill="x", **pad)
        ttk.Label(row, textvariable=self.counts, font=("Segoe UI", 11)).pack(side="left")
        ttk.Label(row, textvariable=self.timing, font=("Segoe UI", 11)).pack(side="right")
        ttk.Label(root, text="Patch day", font=("Segoe UI", 10, "bold")).pack(anchor="w", padx=10)
        self.plan = tk.Listbox(root, font=("Consolas", 10), height=10, activestyle="none")
        self.plan.pack(fill="x", **pad)
        tabs = ttk.Notebook(root)
        tabs.pack(fill="both", expand=True, **pad)
        out = ttk.Frame(tabs)
        self.output = tk.Text(out, font=("Consolas", 9), wrap="none", height=12)
        osb = ttk.Scrollbar(out, orient="vertical", command=self.output.yview)
        self.output.configure(yscrollcommand=osb.set, state="disabled")
        self.output.pack(side="left", fill="both", expand=True)
        osb.pack(side="right", fill="y")
        tabs.add(out, text="Live output")
        self.shown_output = ""
        self.failed = self._table(tabs, "Failed", ("ID", 70), ("Name", 330), ("Why", 460))
        self.recent = self._table(tabs, "Latest", ("ID", 70), ("Name", 330), ("Result", 460))
        self.steps = tk.Listbox(tabs, font=("Consolas", 10))
        tabs.add(self.steps, text="Steps")
        self.seen_steps: list[str] = []
        self.shown_failures = 0
        self.tick()

    def _table(self, tabs, title, *cols):
        frame = ttk.Frame(tabs)
        tree = ttk.Treeview(frame, columns=[c for c, _ in cols], show="headings")
        for c, w in cols:
            tree.heading(c, text=c)
            tree.column(c, width=w, anchor="w", stretch=c != "ID")
        sb = ttk.Scrollbar(frame, orient="vertical", command=tree.yview)
        tree.configure(yscrollcommand=sb.set)
        tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        tabs.add(frame, text=title)
        return tree

    def tick(self):
        plan = read(PLAN)
        items = (plan or {}).get("items", [])
        lines, output = [], []
        for i in items:
            line = f"{MARK.get(i.get('state'), '   ')} {i.get('title', '')}"
            if i.get("detail"):
                line += f"  ({i['detail']})"
            if i.get("state") == "running":
                if i.get("since"):
                    line += f"  running {mmss(time.time() - i['since'])}"
                tail = tail_lines(i.get("log"), 60)
                if tail:
                    line += f"  > {tail[-1].strip()[:90]}"
                    output += [f"--- {i['title']} ({i['log']})"] + tail
            lines.append(line)
        text = "\n".join(output) if output else "No step is printing anything right now."
        if text != self.shown_output:
            self.shown_output = text
            self.output.configure(state="normal")
            self.output.delete("1.0", "end")
            self.output.insert("end", text)
            self.output.see("end")
            self.output.configure(state="disabled")
        if lines != list(self.plan.get(0, "end")):
            self.plan.delete(0, "end")
            for k, line in enumerate(lines):
                self.plan.insert("end", line)
                state = plan["items"][k].get("state")
                self.plan.itemconfig(k, foreground={"done": "#2e7d32", "running": "#1565c0", "failed": "#c62828"}
                                     .get(state, "#555555"))
            self.plan.configure(height=max(3, min(14, len(lines))))
        step = read(STEP)
        if step:
            text = step.get("step", "")
            build = step.get("build") or ""
            self.root.title(f"CDAL patch day {build}".strip())
            self.step.set(text + ("" if step.get("state", "running") == "running" else f"  ({step['state']})"))
            line = f"{time.strftime('%H:%M:%S', time.localtime(step.get('at', time.time())))}  {text}"
            if not self.seen_steps or self.seen_steps[-1] != line:
                self.seen_steps.append(line)
                self.steps.insert("end", line)
                self.steps.see("end")
        prog = read(PROGRESS)
        if prog:
            done, total = prog.get("done", 0), prog.get("total", 0) or 1
            self.bar["value"] = 100 * done / total
            phase = prog.get("phase", "")
            extra = "" if phase in ("resolving", "done") else f"  ({phase})"
            self.counts.set(f"{done:,} of {total:,} IDs   {prog.get('ok', 0):,} resolved   "
                            f"{prog.get('failed', 0):,} failed{extra}")
            left = prog.get("left_s")
            self.timing.set(f"{mmss(prog.get('elapsed_s'))} so far" +
                            (f", about {mmss(left)} left" if left is not None and phase != "done" else ""))
            fails = prog.get("failures", [])
            if len(fails) < self.shown_failures:  # a new resolve started
                self.failed.delete(*self.failed.get_children())
                self.shown_failures = 0
            for f in fails[self.shown_failures:]:
                self.failed.insert("", "end", values=(f["id"], f["name"], f["detail"]))
            self.shown_failures = len(fails)
            self.recent.delete(*self.recent.get_children())
            for r in reversed(prog.get("recent", [])):
                self.recent.insert("", "end", values=(r["id"], r["name"], ("ok  " if r["ok"] else "FAIL  ") + r["detail"]))
        self.root.after(1000, self.tick)


def main():
    import sys

    if len(sys.argv) > 1:
        set_plan(sys.argv[1:])
        return
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == "__main__":
    main()
