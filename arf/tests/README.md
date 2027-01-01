# The distribution's checks of the patches

Checks that Arf! Arch! kept of what its packages count on in this fork. The
[build job](../ci/README.md) runs them on its copy of the source and lists each file with the count of
what passed: `test_distribution.py` before it configures, `test_title_tabs.py` once the library is
built. The [tests of what the fork adds for the haze](#tests-of-what-the-fork-adds-for-the-haze) are
run by hand: the build job does not run them.

## `test_distribution.py`: what the packages count on

| check | what it protects in the distribution |
| ----- | ------------------------------------ |
| the tree has `gtk/gtkwindowcontrols.c`, `gtk/gtkarchmacaccent.c`, `gtk/meson.build`, `meson.build` | the files the other checks read are there |
| the room style is the one the distribution measures | the style of a window that shares the shell bar's row (patch 1), read out of `load_room_style()`, is the text of `fixtures/compact_bars_room.css`; the distribution measures the height of header bars with a copy of it |
| the turning highlight follows `org.arch-mac.look`, on the shared clock | the accent colour is turned by the distribution's look setting and by the clock the whole desktop shares (patch 2) |
| and is built into the library | `gtk/meson.build` lists `gtkarchmacaccent.c` (patch 2) |
| no `meson.build` names the fork's own files or installs a whole source folder | the distribution's GTK package has nothing of `ARF-README.md`, the agents file, `arf/` or `.github/` |

A change of the room style that is meant changes `fixtures/compact_bars_room.css` with it, and the
distribution's copy has to follow.

It reads the source text: nothing is compiled or started.

## `test_title_tabs.py`: the only tab of a title row moves the window (patch 3)

The patch's file is compiled, warnings as errors, against the GTK of the system, into a program
([title_tabs.c](title_tabs.c)) that builds title rows of plain widgets named `AdwTabBar`, `AdwTabBox`
and `AdwTabView`, with the properties the patch reads, and asks the patch which places would move the
window. It runs in a private X server; libadwaita is not needed.

| check | what it protects |
| ----- | ---------------- |
| the file, its header, the call in `gtk_window_handle_init` and the line in `gtk/meson.build` are there; no libadwaita | the patch is whole, and attaches itself |
| the only tab of a title row moves the window | the fault it mends |
| its close button, a button beside the tabs, two tabs, no page, no view, no or hidden window controls, a box in place of the tab box or the tab bar: none moves it | nothing else changes |
| the built library's `GtkWindowHandle` has the gesture ([title_tabs_attach.c](title_tabs_attach.c)) | the library that was built has the patch in it |

Not checked here: a drag with a real pointer, the window moving, Wayland, and libadwaita's own
widgets, whose names and properties no compiler holds to these. The distribution's test suite drags
the tabs of real libadwaita widgets.

## Locally

From the top of a clean checkout, with `python` installed:

```sh
python3 -B arf/tests/test_distribution.py .
python3 -B arf/tests/test_title_tabs.py . --library _arf-build/build/gtk
```

The second needs `gtk4`, a C compiler and `xvfb-run`, and writes only in a temporary folder; without
`--library` it says that the built library was not asked. The first writes nothing. It reads every `meson.build` below the folder it is given, so a `_arf-build` left
in the checkout is read too.

## Tests of what the fork adds for the haze

```sh
python3 -B arf/tests/test_NAME.py LIBDIR
```

for `sheet` (the sheet is loaded), `overrules` (high contrast, GTK_THEME and a broken sheet), `switch`
(ON and OFF, and GTK's own children without it), `value` (a bar's colour), `legend` (a label in the gap
of an outline), `headline` (a headline shrinks to its line) and `fits` (a spaced line that fits is not
broken or cut, and a line without letter spacing is not laid out a second time). LIBDIR holds the built `libgtk-4.so.1` (for a meson build, `BUILD/gtk`).
Each needs a display (Wayland or X11; `mutter --headless` or Xvfb will do), python-gobject and
`glib-compile-schemas`. Without one of them, or without LIBDIR, it says `NOT RUN` and ends with status
0; `arf/ci/build.sh` runs them all under Xvfb and counts that as a failure. It keeps its own settings in memory and its own sheet, so it needs nothing of the distribution and
changes nothing. `org.arch-mac.look.gschema.xml` is a copy of the distribution's file; do not edit it.
