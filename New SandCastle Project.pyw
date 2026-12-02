"""New SandCastle Project: double-click to make a new SandCastle game from the scaffold (tkinter, no console).

The steps are in tools/new_project.py (also runnable from a terminal).
"""
import os
import queue
import sys
import threading
import tkinter as tk
from tkinter import filedialog, ttk

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "tools"))
import new_project as np  # noqa: E402


class App:
    def __init__(self, root):
        self.root = root
        self.lines = queue.Queue()
        self.busy = False
        root.title("New SandCastle Project")
        root.minsize(560, 380)

        f = ttk.Frame(root, padding=12)
        f.pack(fill="both", expand=True)
        f.columnconfigure(1, weight=1)
        f.rowconfigure(5, weight=1)

        ttk.Label(f, text="Project name").grid(row=0, column=0, sticky="w", pady=3)
        self.name = tk.StringVar()
        name_entry = ttk.Entry(f, textvariable=self.name)
        name_entry.grid(row=0, column=1, columnspan=2, sticky="ew", pady=3)
        name_entry.focus_set()

        ttk.Label(f, text="Destination folder").grid(row=1, column=0, sticky="w", pady=3)
        self.dest = tk.StringVar(value=np.DEFAULT_DEST)
        ttk.Entry(f, textvariable=self.dest).grid(row=1, column=1, sticky="ew", pady=3)
        ttk.Button(f, text="Browse...", command=self.browse).grid(row=1, column=2, padx=(6, 0), pady=3)

        self.codespeak = tk.BooleanVar(value=True)
        found = np.codespeak_workflow() is not None
        cb = ttk.Checkbutton(f, text="Set up the CodeSpeak workflow", variable=self.codespeak)
        cb.grid(row=2, column=0, columnspan=3, sticky="w", pady=(8, 0))
        if not found:
            self.codespeak.set(False)
            cb.state(["disabled"])
            ttk.Label(f, text="CodeSpeak isn't found at %s." % np.CODESPEAK, foreground="gray").grid(
                row=3, column=0, columnspan=3, sticky="w")

        btns = ttk.Frame(f)
        btns.grid(row=4, column=0, columnspan=3, sticky="e", pady=8)
        self.vs_btn = ttk.Button(btns, text="Open in Visual Studio", command=self.open_vs)
        self.vs_btn.pack(side="left", padx=(0, 6))
        self.vs_btn.state(["disabled"])
        self.create_btn = ttk.Button(btns, text="Create", command=self.create)
        self.create_btn.pack(side="left")
        self.sln = None
        root.bind("<Return>", lambda _e: self.create())

        box = ttk.Frame(f)
        box.grid(row=5, column=0, columnspan=3, sticky="nsew")
        box.columnconfigure(0, weight=1)
        box.rowconfigure(0, weight=1)
        self.out = tk.Text(box, height=12, wrap="word", state="disabled")
        self.out.grid(row=0, column=0, sticky="nsew")
        sb = ttk.Scrollbar(box, command=self.out.yview)
        sb.grid(row=0, column=1, sticky="ns")
        self.out.configure(yscrollcommand=sb.set)
        self.root.after(100, self.pump)

    def browse(self):
        d = filedialog.askdirectory(initialdir=self.dest.get() or np.DEFAULT_DEST, title="Destination folder")
        if d:
            self.dest.set(os.path.normpath(d))

    def open_vs(self):
        if self.sln:
            self.say(np.open_in_vs(self.sln))

    def say(self, line):
        self.lines.put(line)

    def pump(self):
        while not self.lines.empty():
            line = self.lines.get()
            if line is None:
                self.busy = False
                self.create_btn.state(["!disabled"])
                if self.sln:
                    self.vs_btn.state(["!disabled"])
                continue
            self.out.configure(state="normal")
            self.out.insert("end", line + "\n")
            self.out.see("end")
            self.out.configure(state="disabled")
        self.root.after(100, self.pump)

    def create(self):
        if self.busy:
            return
        name, dest, codespeak = self.name.get().strip(), self.dest.get().strip(), self.codespeak.get()
        self.out.configure(state="normal")
        self.out.delete("1.0", "end")
        self.out.configure(state="disabled")
        problem = np.name_problem(name) or np.target_problem(dest, name)
        if problem:
            self.say(problem)
            return
        self.busy = True
        self.sln = None
        self.vs_btn.state(["disabled"])
        self.create_btn.state(["disabled"])
        threading.Thread(target=self.run, args=(name, dest, codespeak), daemon=True).start()

    def run(self, name, dest, codespeak):
        try:
            target = np.create(name, dest, codespeak, say=self.say)
            self.say("")
            self.say("Done: %s" % target)
            self.sln = os.path.join(target, name + ".slnx")
            for line in np.next_steps(name, target, codespeak):
                self.say(line)
        except np.StepError as e:
            self.say("")
            self.say("FAILED at \"%s\": %s" % (e.step, e.msg))
            if e.step != "Check":
                self.say(np.what_is_there(os.path.join(dest, name)))
        except Exception as e:  # noqa: BLE001  (anything else still shows in the box)
            self.say("")
            self.say("FAILED: %s: %s" % (type(e).__name__, e))
            self.say(np.what_is_there(os.path.join(dest, name)))
        finally:
            self.lines.put(None)


def main():
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == "__main__":
    main()
