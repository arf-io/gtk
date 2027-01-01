#!/usr/bin/env python3
"""A frame's label stands on its top line where the sheet marks both, and the line is open only where
the words are."""
from haze import EMPTY_LEGENDS, check, done, pump, show, start

SHEET = (EMPTY_LEGENDS + "frame > label.stands { --arf-legend: 0; }"
         "frame > label { margin-left: 12px; }"
         "frame { --arf-fieldset: 1; border: 2px solid red; } frame > label { --arf-legend: 1; }"
         "box.section { --arf-fieldset: 1; border: 2px solid red; margin-top: 10px; } label.title { --arf-legend: 1; }")
Gtk = start(SHEET)
from gi.repository import Gdk, Graphene  # noqa: E402

frame = Gtk.Frame(label="Colour", margin_top=30, margin_start=10, margin_end=10)
frame.set_child(Gtk.Box(height_request=60))
box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
box.append(frame)
window = show(box)
outer = frame.compute_bounds(window)[1]
label = frame.get_label_widget().compute_bounds(window)[1]
middle = label.get_y() + label.get_height() / 2
check("the middle of the label is on the top line", abs(middle - outer.get_y()) <= 3, (middle, outer.get_y()))
# a label given the whole width, as libadwaita gives the title of a group
section = Gtk.Box(height_request=60)
section.add_css_class("section")
title = Gtk.Label(label="Colour", xalign=0, valign=Gtk.Align.START, margin_start=20)
title.add_css_class("title")
over = Gtk.Overlay(child=section)
over.add_overlay(title)
window.set_child(over)
pump(0.8)
picture = Gtk.WidgetPaintable.new(over)
snapshot = Gtk.Snapshot()
picture.snapshot(snapshot, over.get_width(), over.get_height())
bounds = Graphene.Rect().init(0, 0, over.get_width(), over.get_height())
texture = window.get_renderer().render_texture(snapshot.to_node(), bounds)
data, stride = Gdk.TextureDownloader.new(texture).download_bytes()
data = data.get_data()


def red(x, y):
    return data[y * stride + x * 4 + 2] > 200


check("the label is given the whole line", title.get_width() > over.get_width() - 30, title.get_width())
check("the line goes on past its words", red(over.get_width() - 40, 11), over.get_width())
check("and is open before them", not red(17, 11))


def open_before(top, label):
    """Whether no red line is drawn just before `label`, at the height of its middle."""
    global data, stride
    window.set_child(top)
    pump(0.8)
    snapshot = Gtk.Snapshot()
    Gtk.WidgetPaintable.new(top).snapshot(snapshot, top.get_width(), top.get_height())
    bounds = Graphene.Rect().init(0, 0, top.get_width(), top.get_height())
    data, stride = Gdk.TextureDownloader.new(window.get_renderer().render_texture(snapshot.to_node(), bounds)).download_bytes()
    data = data.get_data()
    at = label.compute_bounds(top)[1]
    middle = int(at.get_y() + at.get_height() / 2)
    return not any(red(int(at.get_x()) - 4, y) for y in range(middle - 3, middle + 4))


inner = Gtk.Frame(label="Inner title", margin_top=20, margin_start=20, margin_end=20)
inner.set_child(Gtk.Box(height_request=40))
outer_frame = Gtk.Frame(label="Outer", margin_top=30)
outer_frame.set_child(inner)
nested = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, valign=Gtk.Align.START)
nested.append(outer_frame)
check("a frame inside a frame has its line open at its title", open_before(nested, inner.get_label_widget()))
nested.remove(outer_frame)


def places(frame):
    title, child = (w.compute_bounds(frame)[1] for w in (frame.get_label_widget(), frame.get_child()))
    return round(title.get_y()), round(title.get_y() + title.get_height()), round(child.get_y())


for own in (Gtk.Overflow.HIDDEN, Gtk.Overflow.VISIBLE):
    frame = Gtk.Frame(label="Title", margin_top=30, valign=Gtk.Align.START)
    frame.set_overflow(own)
    frame.set_child(Gtk.Box(height_request=40))
    window.set_child(frame)
    pump(0.8)
    as_legend = places(frame)
    frame.get_label_widget().add_css_class("stands")
    pump(0.8)
    stands, overflow = places(frame), frame.get_overflow()
    check(f"a title that stops being a legend moves off the line at once ({own.value_nick})",
          as_legend[0] < 0 and stands[0] >= 0 and stands[2] >= stands[1], (as_legend, stands))
    check(f"and the frame has its own overflow back: {own.value_nick}", overflow == own, overflow)
done()
