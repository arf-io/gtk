#!/usr/bin/env python3
"""A tab bar that is a window's title row can be taken by its only tab (patch 3).
    python3 arf/tests/test_title_tabs.py TREE [--library DIR]

The patch's file is compiled, warnings as errors, into a program that builds title rows of plain
widgets named as libadwaita names its own (title_tabs.c), and runs it in a private X server: it
asks the patch which places would move the window. libadwaita is not used.

--library DIR names the folder of a built libgtk-4: a second program (title_tabs_attach.c) then
asks that library whether its GtkWindowHandle attaches the gesture. Without it that is said to be
not run.

Not run here: a drag with a real pointer, the window moving, Wayland, libadwaita's own widgets.
The distribution's test suite drags real tabs, outside this fork."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
results = []


def check(name, ok, detail=""):
    results.append(bool(ok))
    print(("PASS  " if ok else "FAIL  ") + name + ("" if ok or not detail else f"\n      {str(detail)[-900:]}"))


def finish():
    print(f"\n{sum(results)}/{len(results)} passed")
    sys.exit(0 if results and all(results) else 1)


options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
options.add_argument("tree", type=Path)
options.add_argument("--library", type=Path)
options = options.parse_args()
TREE = options.tree.resolve()

for name in ("gtk/gtkarfarchtitletabs.c", "gtk/gtkarfarchtitletabsprivate.h", "gtk/gtkwindowhandle.c",
             "gtk/meson.build"):
    check(f"the tree has {name}", (TREE / name).is_file())
if not all(results):
    finish()

source = (TREE / "gtk/gtkarfarchtitletabs.c").read_text()
handle = (TREE / "gtk/gtkwindowhandle.c").read_text()
init = re.search(r"^gtk_window_handle_init \(.*?^\}", handle, re.M | re.S)
check("GtkWindowHandle attaches the gesture to itself as it is made",
      init and "gtk_arf_arch_title_tabs_attach (GTK_WIDGET (self));" in init[0])
check("and the file is built into the library", "'gtkarfarchtitletabs.c'" in (TREE / "gtk/meson.build").read_text())
check("it does not use libadwaita", "#include <adwaita" not in source and not re.search(r"\badw_\w+ \(", source))


def run(*argv, **kw):
    return subprocess.run(argv, capture_output=True, text=True, timeout=300, **kw)


flags = run("pkg-config", "--cflags", "--libs", "gtk4")
missing = [what for what, ok in (("a C compiler", shutil.which("cc")), ("xvfb-run", shutil.which("xvfb-run")),
                                 ("GTK's headers", flags.returncode == 0)) if not ok]
# A check that did not run has not passed.
check("what the programs need is installed", not missing, ", ".join(missing))
if missing:
    finish()
flags = flags.stdout.split()
include = next(f[2:] for f in flags if f.startswith("-I") and f.endswith("gtk-4.0"))

with tempfile.TemporaryDirectory(prefix="arf-title-tabs.") as scratch:
    scratch = Path(scratch)
    (scratch / "config.h").write_text("")
    # Copies: an include in quotes is looked for beside its file first, and the tree's headers are
    # not the installed GTK's. For the same reason the compiler is run from this folder.
    for name in ("gtkarfarchtitletabs.c", "gtkarfarchtitletabsprivate.h"):
        shutil.copy(TREE / "gtk" / name, scratch / name)

    def build(program):
        out = scratch / program
        done = run("cc", "-Wall", "-Werror", "-o", str(out), "-include", "gtk/gtk.h", f"-I{include}/gtk",
                   f"-I{scratch}", str(HERE / f"{program}.c"), *flags, cwd=scratch)
        check(f"{program}.c compiles without a warning", done.returncode == 0, done.stderr)
        return out if done.returncode == 0 else None

    def in_x(program, **env):
        env = dict(os.environ, GDK_BACKEND="x11", GSK_RENDERER="cairo", GSETTINGS_BACKEND="memory",
                   NO_AT_BRIDGE="1", DBUS_SESSION_BUS_ADDRESS="unix:path=/nonexistent", **env)
        env.pop("WAYLAND_DISPLAY", None)
        done = run("xvfb-run", "-a", "-s", "-screen 0 1024x768x24 -nolisten tcp", str(program), env=env)
        lines = done.stdout.splitlines()
        for line in lines:
            verdict, _, name = line.partition(" ")
            if verdict in ("PASS", "FAIL"):
                check(name, verdict == "PASS")
        # The program says when it got to its end: one that dies half way has not passed.
        check(f"{program.name} ran to its end", done.returncode == 0 and lines[-1:] == ["END"],
              f"status {done.returncode}: {done.stderr}")

    cases = build("title_tabs")
    if cases:
        in_x(cases)
    if options.library:
        attach = build("title_tabs_attach")
        if attach:
            in_x(attach, LD_LIBRARY_PATH=str(options.library.resolve()))
    else:
        print("NOT RUN  whether the built GtkWindowHandle attaches the gesture: no --library")
finish()
