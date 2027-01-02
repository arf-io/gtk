"""What the tests of the haze share: run a test again with the built GTK, settings in memory and a
sheet of its own, then give it a window to look at."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
EMPTY_LEGENDS = "* { --arf-legend: 0; --arf-fieldset: 0; }\n"   # as the distribution's sheet has it
HERE = Path(__file__).resolve().parent
results = []


def not_run(why):
    print(f"NOT RUN  {why}\n\n0/0 passed")
    sys.exit(0)


def start(sheet, **settings):
    """In the first process: run this test again in a child and leave with its status. In the child:
    set the settings and return Gtk, initialised with `sheet` as the haze sheet."""
    if os.environ.get("ARF_HAZE_CHILD"):
        import gi

        gi.require_version("Gtk", "4.0")
        from gi.repository import Gio

        if os.environ.get("ARF_HAZE_SCHEMA") != "none":
            look = Gio.Settings.new("org.arf-arch.look")
            for key, value in {"style": "haze", **settings}.items():
                look.set_value(key.replace("_", "-"), _variant(look, key.replace("_", "-"), value))
        from gi.repository import Gtk

        Gtk.init()
        maps = Path("/proc/self/maps").read_text()
        if os.environ["LD_LIBRARY_PATH"] + "/libgtk-4" not in maps:
            not_run("the GTK that was loaded is not the built one")
        return Gtk

    sys.exit(child(sheet).returncode)


def child(sheet, more=None, case="", capture=False):
    """Run this test once more as a child that has `sheet`, with `more` over its environment.
    ARF_HAZE_SCHEMA=none in it: a child with no org.arf-arch.look at all."""
    if len(sys.argv) < 2 or not (Path(sys.argv[1]) / "libgtk-4.so.1").exists():
        not_run("no directory with the built libgtk-4.so.1 was named")
    if not (os.environ.get("WAYLAND_DISPLAY") or os.environ.get("DISPLAY")):
        not_run("there is no display")
    if not shutil.which("glib-compile-schemas"):
        not_run("there is no glib-compile-schemas")
    with tempfile.TemporaryDirectory(prefix="arf-haze.") as tmp:
        work = Path(tmp)
        if (more or {}).get("ARF_HAZE_SCHEMA") != "none":
            shutil.copy(HERE / "org.arf-arch.look.gschema.xml", work)
            subprocess.run(["glib-compile-schemas", str(work)], check=True)
        (work / "sheet.css").write_text(sheet)
        env = dict(os.environ, ARF_HAZE_CHILD="1", GSETTINGS_SCHEMA_DIR=str(work),
                   GSETTINGS_BACKEND="memory", ARF_ARCH_HAZE_CSS=str(work / "sheet.css"),
                   XDG_CONFIG_HOME=str(work), XDG_RUNTIME_DIR=os.environ.get("XDG_RUNTIME_DIR", tmp),
                   LD_LIBRARY_PATH=str(Path(sys.argv[1]).resolve()))
        env.pop("ARF_ARCH_NO_HAZE", None)
        env.pop("GTK_THEME", None)
        env.update(more or {}, ARF_HAZE_CASE=case)
        return subprocess.run([sys.executable, "-B", sys.argv[0], sys.argv[1]], env=env, timeout=300,
                              capture_output=capture, text=True)


def cases(table):
    """In the first process: one child for each case of `table`, name: (sheet, env), and one count for
    all of them; in a child, its name."""
    if os.environ.get("ARF_HAZE_CHILD"):
        return os.environ["ARF_HAZE_CASE"]
    passed = total = 0
    failed = False
    for name, (sheet, env) in table.items():
        run = child(sheet, env, case=name, capture=True)
        lines = run.stdout.splitlines()
        tally = next((l for l in reversed(lines) if l.endswith(" passed")), "0/0 passed")
        print("\n".join(l for l in lines if l and l != tally))
        got, of = (int(n) for n in tally.split()[0].split("/"))
        passed, total = passed + got, total + of
        failed |= run.returncode != 0
        if not of or run.returncode not in (0, 1):
            failed = True
            print(f"FAIL  the case {name} did not get to its end\n      {run.stderr.strip()[-600:]}")
    print(f"\n{passed}/{total} passed")
    sys.exit(1 if failed or passed != total else 0)


def _variant(settings, key, value):
    from gi.repository import GLib

    kind = settings.get_value(key).get_type_string()
    return GLib.Variant(kind, value)


def pump(seconds):
    from gi.repository import GLib

    loop = GLib.MainLoop()
    GLib.timeout_add(int(seconds * 1000), loop.quit)
    loop.run()


def show(child, width=360, height=220):
    from gi.repository import Gtk

    window = Gtk.Window(default_width=width, default_height=height)
    window.set_child(child)
    window.present()
    pump(0.8)
    return window


def widgets(widget, css_name):
    child = widget.get_first_child()
    while child:
        if child.get_css_name() == css_name:
            yield child
        yield from widgets(child, css_name)
        child = child.get_next_sibling()


def check(name, ok, detail=""):
    results.append(bool(ok))
    print(("PASS  " if ok else "FAIL  ") + name + (f"\n      {detail}" if detail and not ok else ""), flush=True)


def done():
    print(f"\n{sum(results)}/{len(results)} passed")
    sys.exit(0 if all(results) else 1)
