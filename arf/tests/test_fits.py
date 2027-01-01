#!/usr/bin/env python3
"""A line with letter-spacing that has the width it asked for is neither broken nor cut, and a line
without letter-spacing is not laid out a second time for that."""
import time
from haze import check, done, show, start

SHEET = "label.spaced { letter-spacing: 0.09em; }"
Gtk = start(SHEET)
from gi.repository import Gdk, Pango

# A provider of our own, so that the letters are spaced with or without the patch that loads the sheet.
provider = Gtk.CssProvider()
provider.load_from_string(SHEET)
Gtk.StyleContext.add_provider_for_display(Gdk.Display.get_default(), provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)

TEXT = "An update is ready"


def laid(**properties):
    """A centred label, which is given just the width it asks for: its lines, whether it is cut, its height."""
    label = Gtk.Label(label=properties.pop("text", TEXT), halign=Gtk.Align.CENTER, valign=Gtk.Align.START,
                      css_classes=["spaced"], **properties)
    window = show(label, 600, 200)
    layout = label.get_layout()
    result = layout.get_line_count(), layout.is_ellipsized(), label.get_height()
    window.destroy()
    return result


one = laid()
wrapping = laid(wrap=True)
cut = laid(ellipsize=Pango.EllipsizeMode.END)
check("a spaced label that may wrap stays on one line and asks for no second", wrapping[0] == 1
      and wrapping[2] == one[2], (one, wrapping))
check("a spaced label that may be cut short is whole", not cut[1] and cut[0] == 1, cut)
narrow = laid(wrap=True, max_width_chars=8)
check("one that does not fit still wraps", narrow[0] > 1 and narrow[2] > one[2], narrow)
short = laid(ellipsize=Pango.EllipsizeMode.END, max_width_chars=8)
check("and one that does not fit is still cut short", short[1], short)
two = laid(wrap=True, text="An update\nis ready")
check("two paragraphs stay two lines", two[0] == 2, two)


def cost(labels):
    """The seconds it takes to lay every one of `labels` out again."""
    sizes = [(label.get_width(), label.get_height()) for label in labels]
    began = time.process_time()
    for label, (width, height) in zip(labels, sizes):
        label.queue_resize()
        label.measure(Gtk.Orientation.VERTICAL, width)
        label.allocate(width, height, -1, None)
        label.get_layout().get_line_count()
    return time.process_time() - began


# Only a spaced line needs the second layout, which costs more than the first. Spaced and unspaced labels
# are timed by turns and the quickest round of each counts, so that the load of the machine and its speed
# fall out. The bounds, from the quickest rounds: a cut label without letter-spacing takes 0.4 of a spaced
# one's time, and 0.95 if it too is laid out twice; a wrapped one 0.25, and 0.55 (a spaced wrapped line
# is the dearer one in GTK itself).
TEXT = "The quick brown fox jumps over the lazy dog and keeps running far beyond the hedge. "
for name, bound, properties in (("cut", 0.7, {"ellipsize": Pango.EllipsizeMode.END, "max_width_chars": 20}),
                                ("wrapped", 0.4, {"wrap": True, "max_width_chars": 30})):
    rounds, windows = {}, []
    for classes in ([], ["spaced"]):
        labels = [Gtk.Label(label=TEXT * 3 + str(n), css_classes=classes, **properties) for n in range(100)]
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        for label in labels:
            box.append(label)
        windows.append(show(Gtk.ScrolledWindow(child=box), 400, 600))
        rounds[bool(classes)] = labels, []
    for _ in range(15):
        for labels, took in rounds.values():
            took.append(cost(labels))
    plain, spaced = (min(rounds[key][1]) for key in (False, True))
    check(f"a {name} label without letter-spacing is laid out once", plain < bound * spaced,
          f"{plain * 1e4:.0f} us a label, spaced {spaced * 1e4:.0f} us")
    for window in windows:
        window.destroy()
done()
