#!/bin/sh
# Host tests of sticktime_sim + sticktime_ui (MSYS2 or Linux; run from anywhere).
#
#   sh sticktime/test/sim_host_test.sh            build and run all host tests
#   SKIP_BUILD=1 sh sticktime/test/sim_host_test.sh
#
# Requires a POSIX C toolchain (MSYS2 gcc or Linux cc) and a Tinkerglass checkout for the UI
# toolkit sources (TG_CHECKOUT, default vendor/tinkerglass), fonts included.
#
# Each test uses its own fresh run directory (MSYS2/Cygwin AF_UNIX socket files are unreliable
# when the same path is deleted and re-created right away).
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
MOD="$ROOT/sticktime"
OUT=${OUT:-build/sticktime-host}
EXE=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) EXE=.exe ;; esac
TG=${TG_CHECKOUT:-$ROOT/vendor/tinkerglass}
if [ -z "${PYTHON:-}" ]; then
    if [ -x "$ROOT/tools/python/python.exe" ]; then PYTHON="$ROOT/tools/python/python.exe"
    elif command -v python3 >/dev/null 2>&1; then PYTHON=python3
    else PYTHON=python; fi
fi
export TG_UI_FONTS="$TG/device/lib/ui/font"
SIM="$OUT/sticktime_sim$EXE"
UI="$OUT/sticktime_ui$EXE"
REPLAY="$OUT/stream_replay$EXE"
FREAD="$OUT/frame_read$EXE"
KEYSEND="$OUT/key_send$EXE"
TGTEST="$OUT/input_tg_test$EXE"
TF="$OUT/tf-$$"
rm -rf "$TF"
mkdir -p "$TF" || exit 1
killall() {
    for p in "$@"; do kill "$p" 2>/dev/null; done
}
fail() { echo "FAIL: $*" >&2; exit 1; }
pass() { echo "PASS: $*"; }

if [ "${SKIP_BUILD:-0}" != 1 ]; then
    echo "== build =="
    sh "$MOD/test/build_host.sh" > "$OUT/build.log" 2>&1 || { tail -30 "$OUT/build.log"; fail "host build"; }
fi
# Note: on MSYS2/Windows, right after a fresh rebuild, Windows' scanner can hold the new exes
# for ~20 s and Cygwin AF_UNIX connects fail with ENOENT meanwhile (environment quirk, not the
# code). If a test fails that way just after a build, wait a moment and run with SKIP_BUILD=1.

echo "== 1. input_tg against the scripted ELRS stream =="
RUN="$TF/t1"
mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime"
export TG_RUN_ROOT="$RUN"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
FRAME="$RUN/guerradr_sticktime/frame"
KEYS="$RUN/guerradr_sticktime/keys.sock"
"$REPLAY" --path "$SOCK" --duration 3.7 > "$OUT/replay.log" 2>&1 &
RP=$!
sleep 0.3
"$TGTEST" "$SOCK" || fail "input_tg_test"
wait "$RP" || true
grep -q 'stream_replay: sent' "$OUT/replay.log" || fail "stream_replay did not finish"
pass "input_tg: center -> moved -> failsafe -> recovered -> EOF"

echo "== 2. sticktime_sim: tg frame file, keys socket, --frames =="
RUN="$TF/t2"
mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime"
export TG_RUN_ROOT="$RUN"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
FRAME="$RUN/guerradr_sticktime/frame"
KEYS="$RUN/guerradr_sticktime/keys.sock"
# replay script (relative to replay start): 0-1.0 center, 1.0-2.0 sticks moved, one failsafe
# record at 2.0 then silence, 2.5-8.0 recovered. The sim starts 0.4 s later, so its 60 Hz frames
# show: LINK_OK, then FAILSAFE at ~1.7-2.1 s, then LINK_OK again.
"$REPLAY" --path "$SOCK" --duration 8 > "$OUT/replay.log" 2>&1 &
RP=$!
sleep 0.4
"$SIM" --base "$RUN/guerradr_sticktime" --video tg --size 854x480 --frames 330 > "$OUT/sim.log" 2>&1 &
SP=$!
i=0
while [ $i -lt 300 ] && [ ! -s "$FRAME" ]; do sleep 0.1; i=$((i + 1)); done
[ -s "$FRAME" ] || { cat "$OUT/sim.log" >&2; fail "frame file did not appear"; }
# The sim connects to the stream when it starts; the replay's timeline (0-1.0 center, 1.0-2.0
# sticks moved, one failsafe record at 2.0 then silence, 2.5-8.0 recovered) starts at that
# connect. Wait for LINK_OK, then for the failsafe window and the recovery via the header flags.
i=0
while [ $i -lt 100 ]; do
    "$FREAD" "$FRAME" > "$OUT/frame1.txt" 2>&1 && grep -q 'flags=0x1' "$OUT/frame1.txt" && break
    sleep 0.1; i=$((i + 1))
done
cat "$OUT/frame1.txt"
grep -q 'frame: 854x480' "$OUT/frame1.txt" || fail "unexpected frame size"
grep -q 'flags=0x1' "$OUT/frame1.txt" || { cat "$OUT/sim.log" >&2; fail "frame flags never showed LINK_OK"; }
SEQ1=$(sed -n 's/.*seq=\([0-9]*\).*/\1/p' "$OUT/frame1.txt")
[ -n "$SEQ1" ] && [ "$SEQ1" -gt 0 ] || fail "seq did not advance ($SEQ1)"
pass "frame header valid, seq advances, LINK_OK flag set"
"$KEYSEND" "$KEYS" "R" || fail "key_send R"
sleep 0.3
"$FREAD" "$FRAME" > "$OUT/frame2.txt" 2>&1 || { cat "$OUT/frame2.txt" >&2; fail "frame_read 2"; }
SEQ3=$(sed -n 's/.*seq=\([0-9]*\).*/\1/p' "$OUT/frame2.txt")
[ -n "$SEQ3" ] && [ "$SEQ3" -gt "$SEQ1" ] || fail "seq did not keep advancing after a key"
i=0
while [ $i -lt 80 ]; do
    "$FREAD" "$FRAME" > "$OUT/frame3.txt" 2>&1 && grep -q 'flags=0x2' "$OUT/frame3.txt" && break
    sleep 0.1; i=$((i + 1))
done
if ! grep -q 'flags=0x2' "$OUT/frame3.txt"; then
    cat "$OUT/frame3.txt" >&2; cat "$OUT/sim.log" >&2; fail "frame flags never showed FAILSAFE in the silence window"
fi
pass "key socket accepted a key; FAILSAFE flag surfaced in the frame header"
i=0
while [ $i -lt 80 ]; do
    "$FREAD" "$FRAME" > "$OUT/frame4.txt" 2>&1 && grep -q 'flags=0x1' "$OUT/frame4.txt" && break
    sleep 0.1; i=$((i + 1))
done
grep -q 'flags=0x1' "$OUT/frame4.txt" || { cat "$OUT/frame4.txt" >&2; fail "frame flags did not return to LINK_OK after recovery"; }
pass "recovered after the failsafe window"
wait "$SP" || fail "sticktime_sim exited non-zero"
wait "$RP" || true
[ ! -e "$FRAME" ] || fail "frame file left behind"
[ ! -e "$KEYS" ] || fail "key socket left behind"
grep -q 'game: loaded /SCRIPTS/TOOLS/StickTime.lua' "$OUT/sim.log" || { cat "$OUT/sim.log" >&2; fail "game not loaded"; }
pass "sim exited cleanly, frame file and key socket removed"

echo "== 3. sticktime_ui (host, TG_HOST) with sticktime_sim and the ELRS stream =="
RUN="$TF/t3"
mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime" "$OUT/ui"
export TG_RUN_ROOT="$RUN"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
KEYS="$RUN/guerradr_sticktime/keys.sock"
rm -f "$OUT"/ui/*.ppm
"$REPLAY" --path "$SOCK" --duration 8 > "$OUT/replay.log" 2>&1 &
RP=$!
sleep 0.3
T=""
k=0
while [ $k -lt 25 ]; do T="${T}TIMEOUT,"; k=$((k + 1)); done
export TG_UI_KEYS="${T}OK,${T}${T}DOWN,${T}${T}EXIT"
export TG_UI_DUMP="$OUT/ui/frame-%03d.ppm"
export STICKTIME_UI_SNAPSHOT_MS=250
export STICKTIME_UI_RUN_MS=3500
"$UI" > "$OUT/ui.log" 2>&1 || {
    cat "$OUT/ui.log" >&2; fail "sticktime_ui exited non-zero"; }
wait "$RP" || true
tail -4 "$OUT/ui.log"
N=$(ls "$OUT"/ui/*.ppm 2>/dev/null | wc -l | tr -d ' ')
[ "$N" -ge 4 ] || fail "ui wrote only $N frames"
echo "ui presented $N frames"
LAST=$(ls "$OUT"/ui/*.ppm | tail -1)
"$PYTHON" - "$LAST" <<'EOF'
import sys
p = sys.argv[1]
with open(p, 'rb') as f:
    assert f.readline().strip() == b'P6'
    w, h = map(int, f.readline().split())
    f.readline()
    data = f.read(w * h * 3)
assert w == 1920 and h == 1080, (w, h)
seen = set()
for y in range(0, h, 40):
    for x in range(0, w, 40):
        i = (y * w + x) * 3
        seen.add(data[i:i+3])
print("ui last frame: distinct sampled colours:", len(seen))
sys.exit(0 if len(seen) > 20 else 1)
EOF
sleep 0.3
if ps -W 2>/dev/null | grep -i sticktime_sim | grep -q "$TF"; then fail "sticktime_sim still running after ui closed"; fi
[ ! -e "$KEYS" ] || fail "key socket left behind after ui exit"
pass "ui opened, showed frames, forwarded keys, exited and cleaned up"

echo "== 4. headless scenario through the ported sim (png/none backends) =="
rm -rf "$OUT/base" "$OUT/shots"; mkdir -p "$OUT/shots"
"$SIM" --scenario "$MOD/test/scenario_smoke.lua" --base "$OUT/base" --size 640x480 --png-dir "$OUT/shots" > "$OUT/scen.log" 2>&1 || {
    cat "$OUT/scen.log" >&2; fail "scenario_smoke"; }
[ -s "$OUT/shots/menu.png" ] || fail "scenario shot missing"
pass "headless scenario: game boots to the menu and draws"

echo "all sticktime host tests passed"
