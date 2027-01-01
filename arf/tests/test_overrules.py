#!/usr/bin/env python3
"""What the person asked for wins over the haze: high contrast, GTK_THEME. A sheet that is empty or
has an error is no sheet."""
from haze import cases, check, done, pump, show, start

SHEET = "label.probe { color: rgb(1, 2, 3); }"
CASES = {
    "sheet": (SHEET, None),
    "GTK_THEME": (SHEET, {"GTK_THEME": "Adwaita"}),
    "empty": ("/* nothing */\n", None),
    "broken": (SHEET + " label.other { color: no such colour; }", None),
}
case = cases(CASES)
Gtk = start(CASES[case][0])
from gi.repository import Gdk, Gio  # noqa: E402

look = Gio.Settings.new("org.arch-mac.look")
# a program's own style that uses the named accent colour
provider = Gtk.CssProvider()
provider.load_from_string("label.accent { color: @accent_color; }")
Gtk.StyleContext.add_provider_for_display(Gdk.Display.get_default(), provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION)
probe = Gtk.Label(label="probe", css_classes=["probe"])
accent = Gtk.Label(label="accent", css_classes=["accent"])
box = Gtk.Box()
box.append(probe)
box.append(accent)
show(box)


def colour(label):
    c = label.get_color()
    return round(c.red * 255), round(c.green * 255), round(c.blue * 255)


def hazed():
    pump(0.5)
    return colour(probe) == (1, 2, 3)


if case == "sheet":
    settings = Gtk.Settings.get_default()
    theme = settings.get_property("gtk-theme-name")
    check("with nothing said against it the sheet is shown", hazed(), colour(probe))
    settings.set_property("gtk-interface-contrast", Gtk.InterfaceContrast.MORE)
    check("with more contrast asked for it is taken away", not hazed(), colour(probe))
    settings.set_property("gtk-interface-contrast", Gtk.InterfaceContrast.NO_PREFERENCE)
    check("and comes back when that ends", hazed(), colour(probe))
    settings.set_property("gtk-theme-name", "HighContrastInverse")
    check("with a HighContrast theme it is taken away", not hazed(), colour(probe))
    settings.set_property("gtk-theme-name", theme)
    check("and comes back with another theme", hazed(), colour(probe))
elif case == "GTK_THEME":
    check("with GTK_THEME set there is no haze", not hazed(), colour(probe))
else:
    got = colour(accent)
    look.set_string("style", "plain")
    pump(0.5)
    check(f"a sheet that is {case} leaves the accent colour as under plain", got == colour(accent), (got, colour(accent)))
done()
