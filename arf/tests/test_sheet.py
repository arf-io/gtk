#!/usr/bin/env python3
"""The haze sheet is loaded with the look's properties, and the served fact sets --arf-own-ground."""
import atexit
import os
import shutil
import tempfile
from pathlib import Path

from haze import check, done, pump, show, start

SHEET = """
window { background: none; box-shadow: none; }
label.probe { min-width: calc(100px * var(--arf-own-ground) + 10px * var(--arf-glass) + 1px); }
"""
if not os.environ.get("ARF_HAZE_CHILD"):
    # a runtime folder of its own, where the test can put arf/grounds; the child gets it from this
    # environment, and a display named without a path lies in the old one
    runtime = tempfile.mkdtemp(prefix="arf-run.", dir=os.environ.get("TMPDIR"))
    atexit.register(shutil.rmtree, runtime, ignore_errors=True)
    display = os.environ.get("WAYLAND_DISPLAY")
    if display:
        os.environ["WAYLAND_DISPLAY"] = os.path.join(os.environ.get("XDG_RUNTIME_DIR", ""), display)
    os.environ["XDG_RUNTIME_DIR"] = runtime

Gtk = start(SHEET, see_through=1.0, accent_step_ms=2000, turn_seconds=1800)

label = Gtk.Label(css_classes=["probe"])
box = Gtk.Box()
box.append(label)
show(box)


def minimum():
    return label.measure(Gtk.Orientation.HORIZONTAL, -1)[0]


check("the sheet and its properties are there: 100 own ground + 10 x glass 0.3 + 1", minimum() == 104, minimum())
served = Path(os.environ["XDG_RUNTIME_DIR"]) / "arf" / "grounds"
had = served.exists()
served.parent.mkdir(exist_ok=True)
served.touch()
pump(3.5)
check("with arf/grounds there is no ground of one's own, from the next step", minimum() == 4, minimum())
if not had:
    served.unlink()
done()
