#!/usr/bin/env bash
# Build this fork's GTK 4 and run the checks in arf/tests and the upstream tests of
# the code its patches touch. For Arch Linux.
#
#   arf/ci/build.sh --deps        print the packages needed, one per line
#   arf/ci/build.sh [BUILD_DIR]   configure, compile and test
#                                 (default BUILD_DIR: _arf-build in the checkout)
#
# The patch arch-mac needs arch_mac_look_clock.h: the copy in arf/ci/include is
# used, or the one in the directory ARCH_MAC_LOOK_INCLUDE names.
#
# What the script writes goes into BUILD_DIR (while the tests run, Xvfb and the
# session bus also use /tmp, and programs /dev/shm). The build does not use the
# network.
#
# Exit status 0 means that the build succeeded, the checks in arf/tests passed and
# every test that was run passed. Checks that failed or did not run give a non-zero
# status. So does a test or a case of one that failed, was skipped or did not run
# at all, unless it is named in `leave_out` or `may_skip` below, with the reason.

set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)

# The upstream suites of testsuite/ that exercise the files the patches touch
# (README.md says which covers what).
suites=(gtk css gdk a11y reftest)
# Upstream's main merge request job tests X11, its release job Wayland.
setups=(wayland x11)
# What upstream's .gitlab-ci/run-tests.sh never runs.
never=(failing flaky headless gsk-compare-broadway)

# Tests left out whole, one per line: SETUP|MESON TEST NAME|WHY
# SETUP may be *.
leave_out=(
  # The container has no /dev/udmabuf (and a GitHub runner gives it none).
  '*|dmabuf-support|needs /dev/udmabuf: "Failed to open /dev/udmabuf: No such file or directory"'
  # It prints no TAP, so meson reports "skipped" whether it worked or not.
  '*|displayclose|prints nothing in the TAP protocol it is registered with: meson always says skipped'
)
# The focus tests want a focused window, which the headless mutter does not give
# ("window did not get focus. Headless display?"). They run in the x11 setup.
for name in 'basic tab' 'basic tab-backward' 'basic left' 'basic right' \
    'widget-factory tab' 'widget-factory tab-backward' 'widget-factory left' \
    'widget-factory2 tab' 'widget-factory2 tab-backward'; do
  leave_out+=("wayland|$name|the headless mutter gives the window no focus; runs on x11")
done

# Cases that upstream's test may skip here, one per line:
# SETUP|MESON TEST NAME|TEXT OF THE SKIP MESSAGE|WHY
# The test runs, and every other skip and every failure in it still fails.
may_skip=(
  '*|colorstate|udmabuf|the container has no /dev/udmabuf'
  "*|memorytexture|the glypin-based pixbuf png loader mis-rounds|upstream's test skips this always (glycin#261)"
  "*|memorytexture|the pixbuf tiff loader is broken|upstream's test skips this always (gdk-pixbuf#100)"
  'wayland|encoding|No X11 display|an X11 case; runs on x11'
  'wayland|clipboard-x11|The test requires the X11 backend|an X11 case; runs on x11'
  'x11|subsurface|No subsurface support|X11 has no subsurfaces; runs on wayland'
)

if [[ ${1-} == --deps ]]; then
  sed -e 's/#.*//' -e '/^[[:space:]]*$/d' "$root/arf/ci/packages"
  exit 0
fi

if [[ ${1-} == -* || $# -gt 1 ]]; then
  echo "usage: $0 --deps | [BUILD_DIR]" >&2
  exit 2
fi

out=$(realpath -m -- "${1:-$root/_arf-build}")
if [[ $root/ == "$out"/* ]]; then
  echo "BUILD_DIR must not be the checkout or a directory above it: $out" >&2
  exit 2
fi
# This script deletes parts of BUILD_DIR, so it only takes one of its own.
if [[ -e $out && ! -e $out/.arf-build ]] && [[ -n $(ls -A -- "$out") ]]; then
  echo "BUILD_DIR exists, is not empty and was not made by this script: $out" >&2
  exit 2
fi
include=$(realpath -- "${ARCH_MAC_LOOK_INCLUDE:-$root/arf/ci/include}")
mkdir -p "$out/home" "$out/tmp"
touch "$out/.arf-build"
echo '*' > "$out/.gitignore"

build=$out/build
src=$out/src
cd "$root"

# The checks of arf/tests, and whether each has a result yet: one reads the source
# before anything is built, one runs patch 3 once the library is there.
check=arf/tests/test_distribution.py
checked=
tabs=arf/tests/test_title_tabs.py
tabbed=
# the tests of what the fork adds for the haze; they run the built library under Xvfb
haze=(sheet overrules switch value legend headline fits)
hazed=

results=()
failed=0

# record STATUS NAME [REASON]
record () {
  results+=("$(printf '%-8s %s%s' "$1" "$2" "${3:+  ($3)}")")
  [[ $1 == passed || $1 == 'left out' || $1 == note ]] || failed=1
}

summary () {
  echo
  echo '== Summary'
  printf '%s\n' "${results[@]}"
  echo 'The patches add no upstream test. Those suites say that the patched code builds'
  echo 'and does not break GTK where the shell and the look settings are absent.'
  echo 'test_distribution.py only reads the source text: nothing above runs what patches 1'
  echo 'and 2 do where the shell and the settings are there. test_title_tabs.py runs what'
  echo 'patch 3 decides on stand-ins for libadwaita, without a real pointer.'
  echo 'The other checks of arf/tests run what the haze patches do, under Xvfb with the cairo'
  echo 'renderer: no Wayland compositor, no shell and no libadwaita program.'
  if ((failed)); then
    echo 'RESULT: FAILED'
  else
    echo 'RESULT: passed'
  fi
  exit "$failed"
}

# A build or setup step failed: no test can run.
give_up () {
  record FAILED "$1"
  [[ -n $checked ]] || record 'not run' "$check" "$1 failed"
  [[ -n $tabbed ]] || record 'not run' "$tabs" "$1 failed"
  local t
  [[ -n $hazed ]] || for t in "${haze[@]}"; do record 'not run' "arf/tests/test_$t.py" "$1 failed"; done
  local setup suite
  for setup in "${setups[@]}"; do
    for suite in "${suites[@]}"; do
      record 'not run' "$setup gtk:$suite" "$1 failed"
    done
  done
  summary
}

# The potfiles test runs ./make-pot, which writes po/gtk40.pot into the source
# tree, so build from a copy of the work tree (tracked and new files, as they are
# now). Before HOME changes below, and with it any safe.directory of the caller.
echo '== Copying the source'
rm -rf "$src"
mkdir -p "$src"
git ls-files -z --cached --others --exclude-standard |
  while IFS= read -r -d '' file; do
    if [[ -e $file || -L $file ]]; then
      printf '%s\0' "$file"
    fi
  done |
  tar --null --no-recursion --files-from=- -cf - |
  tar -C "$src" -xf - || give_up 'copying the source'
[[ -f $src/meson.build ]] || give_up 'copying the source'
cd "$src"

export HOME=$out/home
export XDG_CACHE_HOME=$out/home/.cache
export XDG_CONFIG_HOME=$out/home/.config
export XDG_DATA_HOME=$out/home/.local/share
export TMPDIR=$out/tmp
export PYTHONDONTWRITEBYTECODE=1
export LANG=C.UTF-8
export PATH=/usr/bin:$PATH
unset LC_ALL

# The check of arf/tests, on the copy of the source: it needs no build, so a
# failure is seen early. Its last line counts what passed; without that line it
# did not finish.
# run_check SCRIPT [ARGUMENT...], under the command in the array `under`
under=()
run_check () {
  local script=$1 log total status=0
  shift
  echo "== $script"
  log=$out/tmp/$(basename "$script" .py).log
  "${under[@]}" python3 -B "$script" "$@" 2>&1 | tee "$log" || status=$?
  total=$(sed -n 's|^\([0-9]*/[0-9]*\) passed$|\1|p' "$log")
  # 0/0 is a check that says NOT RUN: here, where all it needs is there, that is a failure
  if ((status == 0)) && [[ -n $total && $total != 0/0 ]]; then
    record passed "$script" "$total"
  else
    record FAILED "$script" "${total:-it did not finish, status $status}"
  fi
}
run_check "$check" "$src"
checked=1

echo '== Configuring'
# The package (arch-mac-gtk4) builds with the X11, Wayland and Broadway backends;
# so does this, and with Vulkan (the tests use Mesa's software driver). Left out
# to save time and packages: media, printing, cloudproviders, sysprof, tracker,
# colord, accesskit, introspection, documentation, man pages, demos and examples. No patched file has code that depends on one of them. The
# package's -DG_DISABLE_CAST_CHECKS is left out too, so that the tests check casts.
options=(
  --wrap-mode=nofallback
  -Dbuildtype=debugoptimized
  "-Dc_args=-I$include"
  -Dwayland-backend=true
  -Dx11-backend=true
  -Dbroadway-backend=true
  -Dmedia-gstreamer=disabled
  -Dprint-cups=disabled
  -Dprint-cpdb=disabled
  -Dvulkan=enabled
  -Dcloudproviders=disabled
  -Dsysprof=disabled
  -Dtracker=disabled
  -Dcolord=disabled
  -Daccesskit=disabled
  -Dintrospection=disabled
  -Ddocumentation=false
  -Dman-pages=false
  -Dbuild-demos=false
  -Dbuild-examples=false
  -Dbuild-tests=false
  -Dbuild-testsuite=true
)
if [[ -f $build/build.ninja ]]; then
  meson setup --reconfigure "${options[@]}" "$build" "$src" || give_up configure
else
  rm -rf "$build"
  meson setup "${options[@]}" "$build" "$src" || give_up configure
fi

echo '== Compiling'
meson compile -C "$build" || give_up compile

echo '== Testing'
# GTK's tests set the locale en_US.UTF-8 and abort where it is missing, as in the
# archlinux container. Then it is generated into BUILD_DIR.
if ! locale -a | grep -qix 'en_US\.utf-\?8'; then
  rm -rf "$out/locale"
  mkdir -p "$out/locale"
  localedef -i en_US -f UTF-8 "$out/locale/en_US.UTF-8" || give_up 'generating the locale en_US.UTF-8'
  # LOCPATH hides the system's locales, C.UTF-8 among them.
  cp -r /usr/lib/locale/C.utf8 "$out/locale/C.UTF-8"
  export LOCPATH=$out/locale
fi
# The test session is private: nothing of the caller's desktop.
unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS DBUS_SYSTEM_BUS_ADDRESS
unset GDK_BACKEND GTK_THEME GSK_RENDERER G_MESSAGES_DEBUG ARCH_MAC_NO_ACCENT
export NO_AT_BRIDGE=1

# Patch 3, with the library that was just built.
run_check "$tabs" "$src" --library "$build/gtk"
tabbed=1

# A socket path is limited to 107 bytes. This short name for $out/tmp keeps a
# deep BUILD_DIR working.
exec 9< "$out/tmp"
runtime=/proc/$$/fd/9/runtime
rm -rf "$out/tmp/runtime"
mkdir -m 700 "$out/tmp/runtime"
export XDG_RUNTIME_DIR=$runtime

# What the fork adds for the haze, each under an X server of its own.
under=(env GSK_RENDERER=cairo GDK_BACKEND=x11 xvfb-run -a -s '-screen 0 1280x1024x24')
for t in "${haze[@]}"; do
  run_check "arf/tests/test_$t.py" "$build/gtk"
done
under=()
hazed=1

selection=()
for suite in "${suites[@]}"; do
  selection+=("--suite=gtk:$suite")
done
for suite in "${never[@]}"; do
  selection+=("--no-suite=$suite")
done

logs=$build/meson-logs
printf '%s\n' "${leave_out[@]}" > "$out/tmp/leave-out"
printf '%s\n' "${may_skip[@]}" > "$out/tmp/may-skip"

for setup in "${setups[@]}"; do
  echo "== Testing: $setup"
  # What should run, so that a test without a result shows up.
  meson test -C "$build" --no-rebuild --list --setup="$setup" "${selection[@]}" \
    --no-suite="${setup}_failing" > "$logs/arf-$setup.list" || give_up "$setup: listing the tests"

  excluded=()
  for entry in "${leave_out[@]}"; do
    IFS='|' read -r where name reason <<< "$entry"
    if [[ $where == '*' || $where == "$setup" ]]; then
      excluded+=("--exclude=gtk:$name")
    fi
  done

  # As upstream's .gitlab-ci/run-tests.sh runs the two setups.
  if [[ $setup == wayland ]]; then
    session=(mutter --headless --wayland --no-x11 --virtual-monitor 1024x768 --)
  else
    session=(xvfb-run -a -s '-screen 0 1024x768x24 -noreset')
  fi
  rm -f "$logs/arf-$setup.json"
  # The exit status is not enough (a skipped test gives 0); the log is read below.
  status=0
  dbus-run-session -- "${session[@]}" \
    meson test -C "$build" --no-rebuild --print-errorlogs --timeout-multiplier 3 \
      --setup="$setup" --logbase arf "${selection[@]}" \
      --no-suite="${setup}_failing" "${excluded[@]}" || status=$?
  echo "$status" > "$logs/arf-$setup.status"
done

# Every meson test and its case count go to the log here; the lines for the
# summary are STATUS <tab> NAME <tab> REASON.
report=$out/tmp/report
python3 -I - "$logs" "$out/tmp" "$report" "${setups[@]}" <<'PY' || give_up 'reading the test logs'
import json, re, sys
from collections import Counter
from pathlib import Path

logs, tmp, report, setups = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4:]
def rules(name, fields):
    return [l.split('|', fields - 1) for l in (tmp / name).read_text().splitlines() if l]
leave_out, may_skip = rules('leave-out', 3), rules('may-skip', 4)
lines, used, skipped = [], set(), Counter()

def say(status, name, reason=''):
    lines.append(f'{status}\t{name}\t{" ".join(reason.split())[:240]}')

def left(setup, test):
    for where, name, why in leave_out:
        if where in ('*', setup) and test == f'gtk:{name}':
            used.add((where, name))
            return why

def excuse(setup, test, note):
    for where, name, text, why in may_skip:
        if where in ('*', setup) and test == f'gtk:{name}' and text in note:
            used.add((where, name, text))
            return f'skips "{text}": {why}'

for setup in setups:
    listed = [l for l in (logs / f'arf-{setup}.list').read_text().splitlines() if ' - gtk:' in l]
    log = logs / f'arf-{setup}.json'
    entries = {}
    if log.exists():
        for line in log.read_text().splitlines():
            entry = json.loads(line)
            entries[entry['name']] = entry
    if not listed:
        say('FAILED', f'{setup}', 'meson lists no test')
    totals = {}                                  # suite -> Counter
    print(f'== Results: {setup}')
    for full in listed:
        suite, test = full.split(' - ', 1)
        suite = suite.split('+')[0]
        total = totals.setdefault(suite, Counter())
        label = f'{setup}  {full}'
        why = left(setup, test)
        if why is not None:
            total['left out'] += 1
            say('left out', label, why)
            continue
        entry = entries.get(full)
        if entry is None:
            total['bad'] += 1
            say('not run', label, 'meson logged no result')
            continue
        output = entry.get('stdout', '')
        count = Counter()
        number = 0
        for bad, num, rest in re.findall(r'^(not )?ok\b(?: +(\d+))?(.*)$', output, re.M):
            number += bool(num)
            case, directive, note = rest.strip().removeprefix('- ').partition(' # ')
            case = case.strip()
            word = note.split(' ', 1)[0].upper() if directive else ''
            if word in ('SKIP', 'TODO'):
                why = excuse(setup, test, note)
                if why is None:
                    count['bad'] += 1
                    say('not run', f'{label} {case}', note)
                else:
                    count['left out'] += 1
                    skipped[label, why] += 1
            elif bad:
                count['bad'] += 1
                say('FAILED', f'{label} {case}')
            else:
                count['passed'] += 1
        plan = re.search(r'^1\.\.(\d+)', output, re.M)
        if plan and number < int(plan[1]):
            count['bad'] += int(plan[1]) - number
            say('not run', label, f'{int(plan[1]) - number} of {plan[1]} cases have no result')
        if entry['result'] == 'SKIP':
            if not count['bad'] and not count['left out']:
                count['bad'] += 1
                say('not run', label, 'the test was skipped: ' + output[-200:])
        elif entry['result'] != 'OK':
            tail = (output + '\n' + entry.get('stderr', '')).strip().splitlines()[-3:]
            count['bad'] += 1
            say('FAILED', label, f'{entry["result"]}: ' + ' | '.join(tail))
        elif not count:
            count['passed'] += 1                 # a test judged by its exit status
        total['tests'] += 1
        total['cases'] += count['passed']
        total['bad'] += count['bad']
        total['cases left out'] += count['left out']
        print(f'{"ok " if not count["bad"] else "BAD"} {full}: {count["passed"]} cases passed')
    for suite, total in totals.items():
        text = f'{total["tests"]} meson tests ran, {total["cases"]} cases passed'
        if total['cases left out']:
            text += f', {total["cases left out"]} case(s) left out'
        if total['left out']:
            text += f', {total["left out"]} test(s) left out'
        if total['bad']:
            say('FAILED', f'{setup}  {suite}', f'{total["bad"]} not passed; ' + text)
        else:
            say('passed', f'{setup}  {suite}', text)
    status = (logs / f'arf-{setup}.status').read_text().strip()
    if status != '0':
        say('FAILED', f'{setup}  meson test', f'exit status {status}')

for (label, why), n in skipped.items():
    say('left out', f'{label}: {n} case(s)', why)
for where, name, *rest in leave_out:
    if (where, name) not in used:
        say('FAILED', f'leave_out {where} {name}', 'no such test was listed')
for where, name, text, why in may_skip:
    if (where, name, text) not in used:
        # Not a failure: where the machine has what was missing, more runs.
        say('note', f'may_skip {where} {name} "{text}"', 'nothing was skipped for this')

report.write_text(''.join(line + '\n' for line in lines))
PY

# The suites' own lines last, below what did not pass.
while IFS=$'\t' read -r result name reason; do
  record "$result" "$name" "$reason"
done < <(grep -v $'^passed\t' "$report"; grep $'^passed\t' "$report")

summary
