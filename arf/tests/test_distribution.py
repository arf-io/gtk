#!/usr/bin/env python3
"""What the distribution's packages count on in the fork's GTK: the style for a window that shares the one
bar's row (the distribution measures bar heights with a copy, fixtures/compact_bars_room.css), the
turning highlight, and nothing of the fork's own files installed.
    python3 arf/tests/test_distribution.py TREE"""
import json
import re
import sys
from pathlib import Path

results = []


def check(name, ok, detail=""):
    results.append(bool(ok))
    print(("PASS  " if ok else "FAIL  ") + name + ("" if ok or not detail else f"\n      {str(detail)[:600]}"))


def finish():
    print(f"\n{sum(results)}/{len(results)} passed")
    sys.exit(0 if results and all(results) else 1)


if len(sys.argv) != 2:
    sys.exit(__doc__)
TREE = Path(sys.argv[1]).resolve()


def need(name):
    """A file of the fork's tree; without it there is nothing to check."""
    path = TREE / name
    check(f"the tree has {name}", path.is_file(), path)
    if not path.is_file():
        finish()
    return path


controls = need("gtk/gtkwindowcontrols.c").read_text()
block = re.search(r"css = g_strdup_printf \(\n(.*?),\n\s*height\);", controls, re.S)
MACRO = {"W": "window.titlebar-room", "HB": "window.titlebar-room headerbar:not(.default-decoration)"}
css = "" if not block else "".join(
    MACRO[name] if name else json.loads(f'"{text}"')
    for text, name in re.findall(r'"((?:[^"\\]|\\.)*)"|\b(HB|W)\b', re.sub(r"/\*.*?\*/", "", block[1], flags=re.S)))
copy = Path(__file__).resolve().parent / "fixtures/compact_bars_room.css"
check("the room style is the one the distribution measures", copy.is_file() and css == copy.read_text(),
      (css[:200], copy.read_text()[:200] if copy.is_file() else "no fixture"))
accent = need("gtk/gtkarfarchaccent.c").read_text()
check("the turning highlight follows org.arf-arch.look, on the shared clock",
      "org.arf-arch.look" in accent and '#include "arf_arch_look_clock.h"' in accent)
check("and is built into the library", "'gtkarfarchaccent.c'" in need("gtk/meson.build").read_text())
# the fork's own files (ARF-README.md, AGENTS*.md, arf/, .github/) are no part of what the build installs
OWN = re.compile(r"""ARF-README|AGENTS|\.github|['"/]arf['"/]""")
WHOLE = re.compile(r"""install_subdir\s*\(\s*(['"]\.{1,2}/?['"]|meson\.(project_)?source_root)""")
builds = [p for p in TREE.rglob("meson.build") if p.relative_to(TREE).parts[0] not in ("arf", ".github")]
need("meson.build")
named = [f"{p.relative_to(TREE)}: {line.strip()}" for p in builds for line in p.read_text(errors="replace").splitlines()
         if OWN.search(line) or WHOLE.search(line)]
check(f"none of the {len(builds)} meson.build files names the fork's own files or installs a whole source folder",
      builds and not named, named[:5])

finish()
