# The distribution's checks of the patches

Checks that Arf! Arch! kept of what its packages count on in this fork. The
[build job](../ci/README.md) runs them on its copy of the source, before it configures and compiles,
and lists the file with the count of what passed. They read the source text: nothing is compiled or
started.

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

## Locally

From the top of a clean checkout, with `python` installed:

```sh
python3 -B arf/tests/test_distribution.py .
```

It writes nothing. It reads every `meson.build` below the folder it is given, so a `_arf-build` left
in the checkout is read too.
