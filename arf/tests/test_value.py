#!/usr/bin/env python3
"""The filled part of a bar carries the class of its value."""
from haze import check, done, pump, show, start, widgets

SHEET = "progressbar, scale { --arf-value-colours: 1; }"
Gtk = start(SHEET)


def classes(bar, name):
    return [c for c in next(widgets(bar, name)).get_css_classes() if c.startswith("arf-v")]


progress = Gtk.ProgressBar(fraction=0.0)
turned = Gtk.ProgressBar(fraction=0.0, css_classes=["arf-reversed"])
scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0, 100, 1)
box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
for bar in (progress, turned, scale):
    box.append(bar)
show(box)
start_of = (classes(progress, "progress"), classes(turned, "progress"), classes(scale, "highlight"))
check("each starts at its value's class, a turned one at the other end",
      start_of == (["arf-v0"], ["arf-v13"], ["arf-v0"]), start_of)
walk = []
watched = next(widgets(progress, "progress"))
watched.connect("notify::css-classes", lambda *a: walk.extend(int(c[5:]) for c in classes(progress, "progress")))
progress.set_fraction(1.0)
turned.set_fraction(1.0)
scale.set_value(50)
pump(1.5)
end = (classes(progress, "progress"), classes(turned, "progress"), classes(scale, "highlight"))
check("and ends at the new value's", end == (["arf-v13"], ["arf-v0"], ["arf-v7"]), end)
check("on the way it only goes up", walk == sorted(walk) and walk[-1:] == [13], walk)
# a level meter: a new value with every frame, never the same twice running
progress.set_fraction(0.0)
pump(1.5)
from gi.repository import GLib  # noqa: E402

fed = [0]


def feed():
    fed[0] += 1
    progress.set_fraction(1.0 if fed[0] % 2 else 0.9)
    return True


source = GLib.timeout_add(16, feed)
pump(2.0)
GLib.source_remove(source)
got = classes(progress, "progress")
check("a bar fed 90 and 100 % by turns every 16 ms gets their colour", got in (["arf-v12"], ["arf-v13"]), got)
done()
