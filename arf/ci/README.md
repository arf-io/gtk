# Building and testing the fork

`build.sh` builds this tree with meson and runs the checks in [arf/tests](../tests/README.md) and
the upstream tests that exercise the files the patches touch. The patches add no upstream test. It is
what the `build` check runs ([arf-build.yml](../../.github/workflows/arf-build.yml)), in an
`archlinux:base-devel` container. On GitHub's runner the job has taken six and a half to eight
minutes.

## Locally

On Arch Linux, with `base-devel` installed, from the top of a checkout:

```sh
arf/ci/build.sh --deps | sudo pacman -S --needed -
arf/ci/build.sh [BUILD_DIR]        # default: _arf-build
```

It builds a copy of the work tree, uncommitted changes included (upstream's `potfiles` test writes
into the source tree), and keeps its files in `BUILD_DIR`. While
the tests run, Xvfb and the session bus also use `/tmp`, and programs use shared memory in
`/dev/shm`. The build itself fetches nothing. A second run in the same `BUILD_DIR` compiles only
what changed. No running desktop, seat or GPU is needed, and the desktop you are logged in to is
left alone.

The header `arf_arch_look_clock.h` comes from `arf/ci/include/`, which holds a copy of the
distribution's file; `ARF_ARCH_LOOK_INCLUDE=DIR` takes it from `DIR` instead. Do not edit the copy.

## How it is built

As the distribution's package does, with the X11, Wayland and Broadway backends and with Vulkan.
Left out to save time and packages: media, printing, cloudproviders, sysprof, tracker, colord,
accesskit, introspection, documentation, man pages, demos and examples. No patched file has code
that depends on one of them. The package's `-DG_DISABLE_CAST_CHECKS` is left out, so that the tests
check casts.

## What it runs

First the checks of [arf/tests](../tests/README.md), on the copy of the source before it is
configured: `test_distribution.py` reads what the distribution's packages count on, and is listed
with the count that passed. Once the library is compiled, the checks of the haze run it under Xvfb
(a `NOT RUN` fails the build), and `test_title_tabs.py` runs what patch 3
decides, and asks the built library whether `GtkWindowHandle` attaches it.

Then the meson suites `gtk`, `css`, `gdk`, `a11y` and `reftest` of `testsuite/`, each twice, as
upstream's CI runs them: under `mutter --headless` (setup `wayland`) and under Xvfb (setup `x11`).

| Patched file | Tests that exercise it |
| --- | --- |
| `gdk/wayland/gdkdisplay-wayland.c`, `.h`, `gdktoplevel-wayland.c`, `gdktitlebarroom-private.h`, `protocol/arf-titlebar-v1.xml`, `meson.build` | `gdk` and every test that opens a window, in the `wayland` setup |
| `gtk/gtkwindowcontrols.c` | `gtk` (`defaultvalue` and `objects-finalize` construct the widget), `a11y`, `css`, `reftest` |
| `gtk/gtkwindow.c` | `gtk`, `a11y`, `css`, `reftest` |
| `gtk/gtkcssanimatedstyle.c` | `css`, `reftest` |
| `gtk/gtkarfarchaccent.c`, `gtkarfarchaccentprivate.h` | no upstream test beyond what shows a window while the settings schema is absent |
| `gtk/gtkwindowhandle.c` | `gtk`, `a11y`, `css`, `reftest` |
| `gtk/gtkswitch.c`, `gtkrange.c`, `gtkprogressbar.c`, `gtklevelbar.c`, `gtkframe.c`, `gtkwidget.c`, `gtklabel.c` | `gtk`, `a11y`, `css`, `reftest`: they show these widgets as upstream draws them, since no test has the haze sheet; the checks of the haze in `arf/tests` |
| `gtk/gtkarfarchvalue.c`, `gtkarfarchvalueprivate.h`, `gtkarfarchoutline.c`, `gtkarfarchoutlineprivate.h` | no upstream test; `arf/tests/test_value.py` and `test_legend.py` |
| `gtk/gtkarfarchtitletabs.c`, `gtkarfarchtitletabsprivate.h` | no upstream test; `arf/tests/test_title_tabs.py` |
| `gtk/meson.build` | the build |

It ends with a summary: the results of the checks of `arf/tests`, what was left out or did not pass,
then the counts per suite. The status is 0 only when the build succeeded and everything that was to
run passed. A check or a case that was skipped or did not run fails the job, unless it is one of those named in `build.sh`. The logs are in
`BUILD_DIR/build/meson-logs/`.

## What a passing run does not say

The container's mutter has no `arf_titlebar_v1` and there is no `org.arf-arch.look` schema. So the
tests show that the patched code builds and does not break GTK where those are absent. **They do not
exercise the room in the title bar or the turning highlight**, and `test_distribution.py` only reads
their source text. The distribution's own test suite runs them, from outside this fork. The checks of
the haze (patches 4 to 9) do run the built library, with a settings schema and a small sheet of their
own: they show what the patches do for a sheet, not that the distribution's sheet looks right.

## What it does not run

The list of single tests and cases is in `build.sh` (`leave_out` and `may_skip`), each with its
reason, and the summary of every run repeats it. In short:

- `dmabuf-support`, and the `colorstate` cases that need a dmabuf: the container has no
  `/dev/udmabuf`.
- `displayclose`: it prints nothing in the TAP protocol it is registered with, so meson always
  reports it as skipped.
- The `focus` tests under `wayland`: the headless mutter gives the window no focus. They run under
  `x11`.
- Cases that need X11 (under `wayland`) or subsurfaces (under `x11`). They run in the other setup.
- The `memorytexture` cases for the PNG and TIFF pixbuf loaders, which upstream's test always
  skips.
- Upstream's other suites and setups: what it keeps in `failing`, `flaky`, `headless` and
  `gsk-compare-broadway`; the other suites of `testsuite/` (`gsk`, `tools`, `svg` and `introspection`);
  and the Broadway and other extra test setups.
- Upstream's source checks. `gobject-linter` is not in Arch's repositories and upstream lets it
  fail; the `clang-format` comparison is a manual job upstream that fetches from gitlab.gnome.org.
