# GTK 4, the Arf! Arch! fork

## What this fork is and is not

This is [GNOME's GTK](https://gitlab.gnome.org/GNOME/gtk), version 4, with a small series of patches
for Arf! Arch!, a distribution of Arch Linux for Intel Macs. It is not part of GNOME and GNOME does
not support it. Report problems with it in [this fork's issues](https://github.com/arf-io/gtk/issues),
not to GNOME.

## Original intent

GTK is the toolkit that many GNOME programs are built with: it draws their windows, buttons and
header bars. The distribution patches it for two things that only the toolkit can do inside a running
program. In the text below, "the shell" is GNOME Shell, including the distribution's extensions that
run inside it, and "the shell's bar" is its top bar.

**Room in a window's title bar for the shell's bar.** On a small screen, the top bar and a window's
header bar (its title bar with buttons and tabs) take two rows. The idea of the *shared row*: the
program keeps drawing its own header at the very top of the screen, and the shell's bar sits in room
that the header leaves free at its ends: the program's name and menus at the left end, readings and
status at the right. Geometry goes from the shell to the toolkit; no widgets move. It is opt-in: a
window whose program does not answer stays below the top bar, so no control of a program is covered.

**A turning highlight.** Parts of the distribution's look slowly turn through the colour wheel. The
*highlight* (also called the accent colour: the colour of selected text, switches and suggested
buttons) is one of them. The idea: every program computes the hue from one clock that the whole
desktop shares, so that all of them change at the same instants without telling each other.

The goal for both is to cost nothing where they are not used. Without the shell's side, or without the
distribution's settings, a program looks and behaves as with upstream's GTK. No public symbol or
header of GTK changes, so programs built against upstream's GTK 4 run on this one unchanged.

## The modifications

Nine patches, listed in the order in which they are applied. The *series* is these patches as commits
on top of an upstream tag. No patch adds a test to upstream's suite; the distribution's checks
of them are in [`arf/tests/`](arf/tests/README.md).

### The shared row

**1. `windowcontrols: Keep the room the compositor asks for`**

A private Wayland protocol, `arf_titlebar_v1`, tells a window how much to keep free at each end of
its header (`room`: left, right, height), and the window answers (`set_state`): not keeping it,
keeping it, or keeping it beside a sidebar. The *compositor* is the program that puts windows on the
screen, here the distribution's mutter fork.

The room is kept by `GtkWindowControls`, the widget that holds a header's window buttons: while room
is kept, it is an empty space of the asked width and draws no buttons of its own. libadwaita's header
bars use this widget, so libadwaita (GNOME's library of widgets and styles on top of GTK 4) needs no
patch.

Room is kept only when there are controls to keep it with at both ends of the header, so that neither
end is covered; the controls inside an `AdwDialog` (a libadwaita dialog) do not count. While room is
kept, the window has the style class `titlebar-room`, and a style sheet for that class alone gives
the header the row's height and makes the window's background partly see-through under the row. A
sidebar is made at least as wide as the left end, and its own header bar goes below the row. Without
the protocol, or with no room asked, nothing changes.

- Adds: the protocol (`gdk/wayland/protocol/arf-titlebar-v1.xml`, version 1) and private functions
  between GDK and GTK. No public symbol.
- Areas: `gdk/wayland/gdktoplevel-wayland.c`, `gdktitlebarroom-private.h`,
  `gdkdisplay-wayland.c` and `.h`, `gdk/wayland/meson.build`, `gtk/gtkwindowcontrols.c`.
- No test in upstream's suite. [`arf/tests/test_distribution.py`](arf/tests/README.md) reads the
  style sheet out of this patch's source and compares it with the copy the distribution measures
  header heights with. The distribution's test suite has a trial in a headless shell, with a built
  mutter fork and this fork, which checks that the room set by the shell is the room GTK is told and
  that nothing of a program is covered.

### The turning highlight

**2. `window: Turn the accent colour with org.arf-arch.look`**

A *schema* is the declaration of a group of settings. When the setting `accent-mode` of the schema
`org.arf-arch.look` is `look`, GTK adds one *style provider* (a source of CSS rules) for the display.
Its *priority* decides which source wins: themes are lowest, then settings, then a program's own CSS
(application priority), then the person's `gtk.css`. The provider sits at settings priority and
defines `accent_bg_color`, `accent_fg_color`,
`accent_color`, `--accent-bg-color` and `--accent-color`, the names libadwaita uses. It beats the
themes and libadwaita; a program's own CSS and the person's `gtk.css` beat it. GTK's default theme
has its blue built in, so the built-in widgets of a program without libadwaita keep it.

This code runs in every GTK program, so the schema and every key are looked for before use. There is
one timer per display, and none without a window that is mapped (on screen) and not suspended, or
while the screen is locked or blanked (as told by `org.gnome.ScreenSaver`). A step is at least 2
seconds, and at least 8 seconds on battery when `accent-on-battery` is `slow`. The colour is set once
and held, with no timer, when power saver is on, animations are off, reduced motion is asked for, the
settings freeze it on battery, or the hue does not move. A step restyles the windows once and starts
no CSS transition; transitions already running go on. `ARF_ARCH_NO_ACCENT=1` switches it off for one
program, and `G_MESSAGES_DEBUG=arf-arch-accent` makes it tell what it does.

- Adds: no public symbol.
- Areas: `gtk/gtkarfarchaccent.c` and `gtkarfarchaccentprivate.h`, `gtk/gtkwindow.c`,
  `gtk/gtkcssanimatedstyle.c`, `gtk/meson.build`.
- Building it needs the header `arf_arch_look_clock.h`. The fork carries a copy for its own build job
  at `arf/ci/include/arf_arch_look_clock.h` (added in a following commit, before the first release);
  the distribution's file stays the truth, and a test there keeps the two equal.
- No test in upstream's suite. [`arf/tests/test_distribution.py`](arf/tests/README.md) only reads
  that the source names the setting and the shared clock and is built into the library. The
  distribution's test suite runs the built library under a headless Wayland compositor: the colour
  follows the clock, two programs change together, a step starts no transition, and with the mode off
  the pixels are those of the unpatched library.

### The title row made of tabs

**3. `windowhandle: A single tab in a title row moves the window`**

A program may make a tab bar its window's title row, with the window controls in the bar; Ghostty as
the distribution sets it up does. The bar lies in a `GtkWindowHandle`, the widget by which a header
moves its window, but the tabs take every drag to reorder themselves and fill the bar, so nothing is
left to take the window by. A single tab has no order to change: a drag that starts on it moves the
window.

With two or more tabs, in a tab bar below a header bar (no window controls in it), on any button, and
for clicks and double clicks, nothing changes. libadwaita is not linked: its widgets are known by the
type names `AdwTabBar` and `AdwTabBox` and asked for the properties `view` and `n-pages`.

- Adds: no public symbol.
- Areas: `gtk/gtkarfarchtitletabs.c` and `gtkarfarchtitletabsprivate.h`, `gtk/gtkwindowhandle.c`,
  `gtk/meson.build`.
- No test in upstream's suite. [`arf/tests/test_title_tabs.py`](arf/tests/README.md) compiles the
  file and runs what it decides on stand-ins for libadwaita's widgets. The distribution's test suite
  drags real tabs.

### The haze look

The distribution has a look of its own, *haze*, chosen with the setting `style` of
`org.arf-arch.look`. Its style sheet for GTK 4, `haze-gtk4.css`, belongs to the distribution's
`arf-arch-look` package and not to this fork. Patches 4 to 9 are what that sheet cannot do by itself:
one loads it, and five do for it what CSS has no words for. Each of the five acts only on a widget
for which the sheet sets a custom property, so in a program without the sheet every widget is
measured and drawn as upstream's GTK does it.

**4. `window: Load the haze style sheet with org.arf-arch.look`**

With `style` `haze`, every program loads `/usr/share/arf-arch-look/haze-gtk4.css` at settings
priority, and with it a few custom properties on `:root` that change while the program runs:
`--arf-h`, the hue of the clock the desktop shares; `--arf-c`, `--arf-glass`, `--arf-K`,
`--arf-label-face`, `--arf-switch-words` and `--arf-motion`, from the settings; and
`--arf-own-ground`, which is 0 while the file `$XDG_RUNTIME_DIR/arf/grounds` exists (the shell then
draws the ground under a window) and 1 otherwise. The sheet computes its colours from them, so a step
of the hue restyles the windows and parses nothing but these few lines. The timer and its rules are
those of the turning highlight (patch 2): one timer for a display, and none without a window on
screen, with the screen locked, in power saver, with reduced motion or with the look's motion `still`.
The sheet goes in when the first window is realized, so windows take their size with it.

Without the file, without the schema's keys, with another style or with `ARF_ARCH_NO_HAZE=1` nothing
changes. `ARF_ARCH_HAZE_CSS` names another sheet. A sheet that is empty or has a parsing error is not
loaded. A person's `GTK_THEME`, the setting `gtk-interface-contrast` `more` and a theme named
`HighContrast` win over the haze, the two settings also while a program runs.

- Adds: no public symbol.
- Areas: `gtk/gtkarfarchaccent.c`, `gtk/gtkwindow.c`.
- No test in upstream's suite. [`arf/tests/test_sheet.py`](arf/tests/README.md) asks the built
  library whether the sheet is loaded, and `test_overrules.py` what wins over it.

**5. `switch: Show ON and OFF where the sheet asks for them`**

Where the custom property `--arf-switch-words` is `on-off` or `1-0`, a `GtkSwitch` gets two labels,
shown instead of its two images, ON first (mirrored in right-to-left text). The slider lies under
the chosen one, which has the style class `chosen`, and the switch has the class `arf-words`. The
labels are made at the first need and taken away again with the property, so that without it the
switch has upstream's three child nodes. Its role, states, keyboard, dragging and the difference
between `active` and `state` are as upstream has them.

- Adds: no public symbol.
- Areas: `gtk/gtkswitch.c`, `gtk/gtkarfarchaccent.c`, `gtkarfarchaccentprivate.h`.
- No test in upstream's suite. [`arf/tests/test_switch.py`](arf/tests/README.md).

**6. `range, progressbar, levelbar: Colour a bar by its value`**

Where `--arf-value-colours` is 1 on a `GtkScale`, `GtkProgressBar` or `GtkLevelBar`, the filled part
carries one of the style classes `arf-v0` to `arf-v13` for where the value lies between the least
and the most, the other way round on a bar with the class `arf-reversed`. A pulsing bar has none. A
change walks through the classes between, one at a time, at the pace that takes half a second from
end to end, so the colour passes through every colour on the way; a frame is asked for only during
such a walk. The class jumps where the bar is not on
screen, where animations are off and where `--arf-motion` is `still`.

- Adds: no public symbol.
- Areas: `gtk/gtkarfarchvalue.c` and `gtkarfarchvalueprivate.h`, `gtk/gtkrange.c`,
  `gtk/gtkprogressbar.c`, `gtk/gtklevelbar.c`, `gtk/meson.build`.
- No test in upstream's suite. [`arf/tests/test_value.py`](arf/tests/README.md).

**7. `widget, frame: A label in the gap of an outline`**

A widget with `--arf-legend: 1` that lies over the top line of a widget with `--arf-fieldset: 1` in
the same window leaves a gap in that widget's border, as wide as its words and 7px to each side. The
background is not cut. The label of a `GtkFrame` that is such a legend is centred on the frame's top
line and takes no height of its own; the sheet gives the frame the margin above and the padding
below. The gap follows the label when it changes or goes, and a frame's own overflow setting comes
back when its label stops being a legend.

- Adds: no public symbol.
- Areas: `gtk/gtkarfarchoutline.c` and `gtkarfarchoutlineprivate.h`, `gtk/gtkframe.c`,
  `gtk/gtkwidget.c`, `gtk/meson.build`.
- No test in upstream's suite. [`arf/tests/test_legend.py`](arf/tests/README.md).

**8. `label: Shrink a headline to its line`**

A `GtkLabel` whose style has `--arf-fit: 1` never wraps. It asks for the width of its line and takes
less; given less, it is drawn smaller, its baseline and start staying where they are, down to 24px,
and below that the line ends in an ellipsis. Its height stays that of the full size. A label that is
selectable or has links is not shrunk, because the caret, the selection and the pointer are found in
the layout at its own size: it stays one line and ends in an ellipsis.

- Adds: no public symbol.
- Area: `gtk/gtklabel.c`.
- No test in upstream's suite. [`arf/tests/test_headline.py`](arf/tests/README.md).

**9. `label: Do not break or ellipsize a line that fits`**

With `letter-spacing` in its style, a label that is given its natural width was cut with an ellipsis
where it may ellipsize, and broken in two where it may wrap: Pango leaves the letter spacing at the
two ends of a line out of the width it reports and counts it when it ellipsizes or breaks. Such a
label lays its lines out without a width and ellipsizes or wraps only when one of them really is
wider than the label; measuring does the same as drawing. Only a text with a letter spacing
attribute is looked at, and only in a program that can have the haze sheet. Every other label is
given its width once, as upstream does it. The sheet spaces its headings and labels, which is how
the fault showed.

- Adds: no public symbol.
- Area: `gtk/gtklabel.c`.
- No test in upstream's suite. [`arf/tests/test_fits.py`](arf/tests/README.md).

## How this fork relates to the others

- The distribution's **mutter fork**
  ([arf-io/mutter](https://github.com/arf-io/mutter)) implements the compositor side of
  `arf_titlebar_v1` and lets a window reach up under the top bar. Both forks carry the protocol, and
  the copies must stay identical: here it is `gdk/wayland/protocol/arf-titlebar-v1.xml`, there
  `src/wayland/protocol/arf-titlebar-v1.xml`.
- The shell side, which sets how much room each window keeps and draws the bar, is a shell extension
  of the distribution.
- The distribution's **gnome-shell fork**
  ([arf-io/gnome-shell](https://github.com/arf-io/gnome-shell)) lets the shell take the highlight
  colour from a caller; the caller reads the same clock.
- The distribution's **`arf-arch-look` package** provides the settings schema `org.arf-arch.look`,
  the haze style sheet `haze-gtk4.css` that patches 4 to 9 serve, and
  the clock, the header `arf_arch_look_clock.h`. A build needs that header's directory on the
  compiler's include path (the package installs it in `/usr/share/arf-arch-look`).

In packages, the package version is the upstream version and the package release is the fork's build
number. The package also has an epoch, 1, as Arch's gtk4 package does; tags do not carry it.

## Lines, releases and tags

The fork has two *lines* (long-lived branches):

- `main` is what Arf! Arch! ships.
- `next` is for future releases.

A tag belongs to `main` when it is of the same series (the same major and minor number, 4.24) as the
release that `main` ships; every other newer tag belongs to `next` (4.25.x, 4.26.0).

Upstream's stable series have an even minor number (4.24) and its development series an odd one
(4.25). Moving `main` to a new series is one deliberate step.

A *release* of the fork is a tag `<upstream tag>-arf-<build>`, for example `4.24.2-arf-3`, that a
line's history bears out: its commit is on the line's first-parent chain and has two parents: first
the line's previous head, second the upstream tag with the patch commits replayed on it (the
series). Its content is upstream's tag, plus the patches, plus the fork's own files. A line
therefore only moves forward (fast-forward) and is never force-pushed. A tag of that form that the
history does not bear out is a *stray* and releases nothing (the program's model says how it tells).

The first build number for 4.24.2 is 3, because the distribution's GTK 4 package was at version
`1:4.24.2-2` when the fork began to number releases, and the build number becomes the package release.

The fork's own files are `ARF-README.md`, the fork's agents file (`AGENTS.md`, or `AGENTS-override.md`
where upstream has an `AGENTS.md` of its own), everything under `arf/`, `.github/README.md` and
`.github/workflows/arf-*.yml`. They live on the line itself and are never part of the series.

To read the history (with release 4.24.2-arf-3 as the example):

```sh
git log --first-parent main        # releases and changes to the fork's files, then older history
git log 4.24.2..4.24.2-arf-3^2     # the patches of a release, one commit each
git log --first-parent main -- ARF-README.md AGENTS.md AGENTS-override.md arf .github   # the fork's own files
```

And everything a release changes against upstream:

```sh
git diff 4.24.2 4.24.2-arf-3
```

## How a new upstream tag is taken

The program `arf-forks` replays the series on the new tag and builds the release commit as a
candidate. The candidate is built and tested before it is published: the line and the tag are pushed
together. When a patch conflicts, the program stops and reports the patch and the files. A person or a
coding agent then adapts the series and hands it back in. The rules for that are in the fork's agents
file: `AGENTS.md`, which is named `AGENTS-override.md` once an upstream tag brings an `AGENTS.md` of
its own; upstream's file then governs how their code is written, the fork's file governs the patches
and every merge collision, and where the two disagree about those, the fork's file wins.

## Change log

Newest first. Entries above the line "Before the fork had releases" are written by `arf-forks` at each release.

<!-- arf:changelog -->
- **4.24.2-arf-6** (2027-01-02): upstream 4.24.2; 9 patches, every name follows the distribution's, arf-arch: the settings schema is org.arf-arch.look
- **4.24.2-arf-5** (2027-01-02): upstream 4.24.2; 9 patches, six more patches, for the distribution's haze look: its style sheet is loaded; ON and OFF on a switch; a bar coloured by its value; a label in the gap of an outline; a headline that shrinks to its line; a spaced line that fits is not broken or cut
- **4.24.2-arf-4** (2026-12-31): upstream 4.24.2; 3 patches, a third patch: a single tab in a title row moves the window; the look's clock header of 30 December
- **4.24.2-arf-3** (2026-12-28): upstream 4.24.2; 2 patches

### Before the fork had releases

The patches were then kept as files with the distribution's GTK 4 package. "Package release" is the
number of that package, built on upstream 4.24.2.

- **2026-12-27**, package release 2: patch 2 (the turning highlight). A change later the same day,
  under the same release number, made a step start no CSS transition.
- **2026-12-25**, package release 1: patch 1 (`arf_titlebar_v1`).
