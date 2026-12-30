#!/usr/bin/env bash
# Runs the automatic tests on Linux, several at once. The counterpart of test.ps1.
#
#   ./test.sh               core rules, then the interface scripts
#   ./test.sh core          core rules only
#   ./test.sh ui [name…]    interface scripts only, or only those named, such as: ./test.sh ui sea oil
#   PART=2/4 ./test.sh ui   the second of four parts, to spread the scripts over several computers
#
# The game runs on a screen without a monitor and is drawn by the processor, so what the scripts say about the
# drawing speed is left out here, and scripts that do not name a graphics level use the light one (LEVEL).
# Matches over the network run in real time: they come last, one at a time, with a slower server and more patience.
# SHOTS: where logs and pictures go. PARALLEL: how many at once. SIZE: of the window; some scripts count on this one.
# GAME: another program to test, for example "wine /somewhere/H-Hour.exe".
set -uo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
export SHOTS="${SHOTS:-/tmp/gc-shots}" SIZE="${SIZE:-1600x900}" GAME="${GAME:-$root/bin/H-Hour}" LIMIT="${LIMIT:-900}" LEVEL="${LEVEL:-light}" root
parallel="${PARALLEL:-$(nproc)}"
what="${1:-all}"; shift || true
mkdir -p "$SHOTS"
SHOTS="$(cd "$SHOTS" && pwd)"
bad=0

core_test() { timeout "$LIMIT" "$root/bin/gc_tests" "$1" >"$SHOTS/$1.log" 2>&1; echo "$? $1"; }
ui_test() {
    local copy="$SHOTS/$1.script" more began=$SECONDS code
    rm -rf "$copy.saves"   # each run starts without saved battles
    sed -e "s#OUT/#$SHOTS/#g" -e 's/^expect ms .*$//' "$root/tests/ui/$1.txt" |
        awk '$1 == "until" && $5 ~ /^[0-9]+$/ {$5 *= 6} {print}' >"$copy"
    more="$(sed -n 's/^# arguments: //p' "$root/tests/ui/$1.txt" | sed 's/--server-speed 12/--server-speed 3/')"
    # shellcheck disable=SC2086
    timeout "$LIMIT" $GAME --size "$SIZE" --graphics "$LEVEL" --script "$copy" $more >"$SHOTS/$1.log" 2>&1 </dev/null
    code=$?
    ((code == 124)) && echo "TIMED OUT after $LIMIT s" >>"$SHOTS/$1.log"
    echo "$code $1 $((SECONDS - began)) s"
}
export -f core_test ui_test

report() {   # reads "<exit code> <name> …" lines, prints what failed and counts it
    local code name rest failed=0
    while read -r code name rest; do
        [ "$code" = 0 ] && { [ -n "$rest" ] && echo "  passed $name, $rest"; continue; }
        failed=$((failed + 1))
        echo "FAILED $name (code $code) $rest"
        grep -E 'FAIL|SCRIPT|TIMED|rror' "$SHOTS/$name.log" | head -20 | sed 's/^/    /' || true
        echo "    what led to the first failure:"
        grep -a -m1 -B 25 -E 'FAIL|TIMED' "$SHOTS/$name.log" | cut -c1-200 | sed 's/^/    | /' || true
    done
    return "$((failed > 250 ? 250 : failed))"
}

if [ "$what" = core ] || [ "$what" = all ]; then
    mapfile -t names < <(grep -oP '\bT\(\K[a-z0-9]+_[a-z0-9_]+(?=\))' "$root/tests/tests.cpp")
    ((${#names[@]})) || { echo 'no core tests found'; exit 1; }
    report < <(printf '%s\n' "${names[@]}" | xargs -P "$parallel" -I{} bash -c 'core_test {}')
    n=$?; bad=$((bad + n))
    echo "core: ${#names[@]} tests, $n failed"
fi
if [ "$what" = ui ] || [ "$what" = all ]; then
    # the longest first, so that no computer is left with one long script at the end
    if (($#)); then names=("$@"); else mapfile -t names < <(cd "$root/tests/ui" && for f in *.txt; do echo "$(awk '$1 == "wait" {n += $2} {n += 2} END {print n}' "$f") ${f%.txt}"; done | sort -rn | cut -d' ' -f2); fi
    ((${#names[@]})) || { echo 'no interface scripts found'; exit 1; }
    if [ -n "${PART:-}" ]; then mapfile -t names < <(printf '%s\n' "${names[@]}" | awk -v part="${PART%/*}" -v of="${PART#*/}" 'NR % of == part % of'); fi
    timed=() others=()
    for s in "${names[@]}"; do if grep -q -- '^# arguments: .*--server-speed' "$root/tests/ui/$s.txt"; then timed+=("$s"); else others+=("$s"); fi; done
    display=":$((90 + RANDOM % 900))"
    Xvfb "$display" -screen 0 1920x1080x24 -nolisten tcp >/dev/null 2>&1 &
    screen=$!
    trap 'kill $screen 2>/dev/null' EXIT
    export DISPLAY="$display" LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS="${LP_NUM_THREADS:-2}"
    sleep 1
    report < <(printf '%s\n' "${others[@]}" | xargs -r -P "$parallel" -I{} bash -c 'ui_test {}'
               export LP_NUM_THREADS=4; for s in "${timed[@]}"; do ui_test "$s"; done)
    n=$?; bad=$((bad + n))
    checks=$(for s in "${names[@]}"; do grep -c '^ok' "$SHOTS/$s.log"; done | awk '{n += $1} END {print n + 0}')
    echo "interface: ${#names[@]} scripts, $checks checks passed, $n scripts failed. Screenshots: $SHOTS"
fi
exit $((bad ? 1 : 0))
