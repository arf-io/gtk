#!/usr/bin/env python3
"""A label marked --arf-fit stays on one line and is made smaller as its width needs."""
from haze import check, done, pump, show, start

SHEET = ".large-title { --arf-fit: 1; font-size: 76px; }"
Gtk = start(SHEET)



def drawn(widget):
    """the box around what the widget draws"""
    snapshot = Gtk.Snapshot()
    Gtk.WidgetPaintable.new(widget).snapshot(snapshot, widget.get_width(), widget.get_height())
    return snapshot.to_node().get_bounds()


sizes = {}
for name, width in (("roomy", 1100), ("tight", 500)):
    label = Gtk.Label(label="Keep this Big Shot One", css_classes=["large-title"])
    window = show(label, width, 220)
    ink = drawn(label)
    sizes[name] = (label.get_layout().get_line_count(), ink.get_width(), ink.get_height(), label.get_width())
    window.destroy()
check("with room it is set at its size", sizes["roomy"][0] == 1 and sizes["roomy"][2] > 60, sizes)
check("with less it is smaller, on one line, within its width",
      sizes["tight"][0] == 1 and sizes["tight"][2] < sizes["roomy"][2] and sizes["tight"][1] <= sizes["tight"][3], sizes)
for name, properties in (("that can be selected", {"label": "Keep this Big Shot One", "selectable": True}),
                         ("with a link", {"label": 'Keep <a href="a:b">this Big</a> Shot One', "use_markup": True})):
    label = Gtk.Label(css_classes=["large-title"], wrap=True, **properties)
    window = show(label, 500, 220)
    layout = label.get_layout()
    ink = drawn(label)
    got = (layout.get_line_count(), layout.is_ellipsized(), ink.get_height(), ink.get_width(), label.get_width())
    check(f"one {name} keeps its size, on one line, and is cut short",
          got[:2] == (1, True) and got[2] > 60 and got[3] <= got[4], got)
    window.destroy()
label = Gtk.Label(label="Keep this Big Shot One", css_classes=["large-title"])
window = show(label, 500, 220)
smaller = drawn(label).get_height()
label.set_selectable(True)
pump(0.5)
cut = drawn(label).get_height(), label.get_layout().is_ellipsized()
label.set_selectable(False)
pump(0.5)
again = drawn(label).get_height(), label.get_layout().is_ellipsized()
check("made selectable it is cut, made plain again it is shrunk",
      cut[0] > smaller and cut[1] and abs(again[0] - smaller) < 1 and not again[1], (smaller, cut, again))
done()
