#!/usr/bin/env python3
"""A switch says ON and OFF where the sheet asks for it, and stays a switch."""
from haze import cases, check, done, pump, show, start, widgets

SHEET = "switch { --arf-switch-words: on-off; } switch > label { min-width: 40px; }"
case = cases({"haze": (SHEET, None), "no schema": (SHEET, {"ARF_HAZE_SCHEMA": "none"})})
Gtk = start(SHEET)


def children(switch):
    child = switch.get_first_child()
    while child:
        yield child.get_css_name()
        child = child.get_next_sibling()


STOCK = ["image", "image", "slider"]
if case == "no schema":
    switch = Gtk.Switch()
    show(switch)
    check("without the settings a switch has the children of GTK's", list(children(switch)) == STOCK,
          list(children(switch)))
    done()


def state(active, direction):
    switch = Gtk.Switch(active=active, halign=Gtk.Align.START, valign=Gtk.Align.START)
    switch.set_direction(direction)
    box = Gtk.Box()
    box.append(switch)
    window = show(box)
    words = [w for w in widgets(switch, "label") if w.get_child_visible()]
    slider = next(widgets(switch, "slider"))
    chosen = [w for w in words if w.has_css_class("chosen")]
    under = False
    if len(chosen) == 1:
        word = chosen[0].compute_bounds(switch)[1]
        lit = slider.compute_bounds(switch)[1]
        under = lit.get_x() <= word.get_x() + word.get_width() / 2 <= lit.get_x() + lit.get_width()
    result = (sorted(w.get_text().upper() for w in words), [w.get_text().upper() for w in chosen], under,
              switch.get_accessible_role().value_nick)
    window.destroy()
    return result


for name, active, direction, said in (("on", True, Gtk.TextDirection.LTR, "ON"),
                                      ("off", False, Gtk.TextDirection.LTR, "OFF"),
                                      ("on, right to left", True, Gtk.TextDirection.RTL, "ON")):
    got = state(active, direction)
    check(f"{name}: two words, {said} chosen and under the slider, still a switch",
          got == (["OFF", "ON"], [said], True, "switch"), got)
from gi.repository import Gio  # noqa: E402

look = Gio.Settings.new("org.arf-arch.look")
switch = Gtk.Switch()
show(switch)
seen = []
for style in ("plain", "haze", "plain"):
    look.set_string("style", style)
    pump(0.5)
    seen.append(list(children(switch)))
check("under plain it has the children of GTK's, before and after the haze",
      seen == [STOCK, STOCK + ["label", "label"], STOCK], seen)
done()
