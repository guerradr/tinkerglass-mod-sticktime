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
NV12T="$OUT/nv12_test$EXE"
TGTEST="$OUT/input_tg_test$EXE"
# Short path: Cygwin AF_UNIX socket paths have to stay well under sun_path's 108 bytes.
TF="build/tf-$$"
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

echo "== 2b. RC input selector: --input dji_rc is a neutral stub, no stream connect =="
RUN="$TF/t2b"
mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime"
export TG_RUN_ROOT="$RUN"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
FRAME="$RUN/guerradr_sticktime/frame"
"$REPLAY" --path "$SOCK" --duration 2 > "$OUT/replay2b.log" 2>&1 &
RP=$!
sleep 0.3
"$SIM" --base "$RUN/guerradr_sticktime" --video tg --size 640x360 --frames 90 --input dji_rc > "$OUT/sim2b.log" 2>&1 &
SP=$!
i=0
while [ $i -lt 60 ] && [ ! -s "$FRAME" ]; do sleep 0.1; i=$((i + 1)); done
sleep 0.3
"$FREAD" "$FRAME" > "$OUT/frame2b.txt" 2>&1 || { cat "$OUT/frame2b.txt" >&2; fail "frame_read 2b"; }
cat "$OUT/frame2b.txt"
grep -q 'flags=0x4' "$OUT/frame2b.txt" || fail "dji_rc stub should report NO_RC (flags=0x4)"
wait "$SP" || fail "sim --input dji_rc exited non-zero"
wait "$RP" || true
grep -q 'sent 0 records' "$OUT/replay2b.log" || { cat "$OUT/replay2b.log" >&2; fail "dji_rc stub connected to the ELRS stream"; }
pass "input selector: dji_rc stub stays neutral (NO_RC) and never opens the ELRS stream"

echo "== 2c. shared-memory frame fd transport (STICKTIME_FRAME_FD): no frame file in the run dir =="
RUN="$TF/t2c"
mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime"
export TG_RUN_ROOT="$RUN"
SHM="$RUN/shmframe"
: > "$SHM"
( exec 9<>"$SHM"; STICKTIME_FRAME_FD=9 "$SIM" --base "$RUN/guerradr_sticktime" --video tg --size 640x360 --frames 30 --input dji_rc > "$OUT/sim2c.log" 2>&1 ) || {
    cat "$OUT/sim2c.log" >&2; fail "sim with frame fd exited non-zero"; }
grep -q 'shared-memory frame buffer (RAM fd 9), 640x360' "$OUT/sim2c.log" || {
    cat "$OUT/sim2c.log" >&2; fail "sim did not use the shared-memory frame fd"; }
[ ! -e "$RUN/guerradr_sticktime/frame" ] || fail "sim created a frame file despite STICKTIME_FRAME_FD"
"$FREAD" "$SHM" > "$OUT/frame2c.txt" 2>&1 || { cat "$OUT/frame2c.txt" >&2; fail "frame_read on the shm frame"; }
cat "$OUT/frame2c.txt"
grep -q 'frame: 640x360' "$OUT/frame2c.txt" || fail "unexpected frame size in the shm frame"
grep -q 'flags=0x4' "$OUT/frame2c.txt" || fail "shm frame flags not NO_RC"
pass "frame fd transport: sim maps the inherited RAM buffer and creates no frame file"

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

echo "== 4a. RGB565 -> NV12 converters (mono + stereo eye) =="
"$NV12T" || fail "nv12_test"
pass "RGB565 -> NV12 converters: nearest-neighbour mono and stereo eyes"
"$PYTHON" "$MOD/tools/embed_assets.py" --check > "$OUT/embed_check.log" 2>&1 || { cat "$OUT/embed_check.log" >&2; fail "embed_assets --check"; }
pass "embedded assets: src/assets_embed.c matches assets/sd and the fonts"

echo "== 4b. resolution ladder (640x360, 960x540, 1280x720) =="
for res in 640x360 960x540 1280x720; do
    rm -rf "$OUT/layout-$res" "$OUT/shots-$res"
    mkdir -p "$OUT/shots-$res"
    "$SIM" --scenario "$MOD/test/scenario_layout.lua" --base "$OUT/layout-$res" --size "$res" \
        --png-dir "$OUT/shots-$res" > "$OUT/layout-$res.log" 2>&1 || {
        cat "$OUT/layout-$res.log" >&2; fail "layout scenario at $res"; }
    [ -s "$OUT/shots-$res/menu.png" ] && [ -s "$OUT/shots-$res/fly.png" ] || fail "layout shots missing at $res"
done
pass "layout scenarios render the menu and a race frame at all three sizes"

echo "== 4c. stereo game patch: SBS frame, parallax, zero-disparity HUD =="
rm -rf "$OUT/stereo-base" "$OUT/shots-stereo"; mkdir -p "$OUT/shots-stereo"
"$SIM" --scenario "$MOD/test/scenario_stereo.lua" --base "$OUT/stereo-base" --size 1280x360 --ipd 0.08 \
    --png-dir "$OUT/shots-stereo" > "$OUT/stereo.log" 2>&1 || {
    cat "$OUT/stereo.log" >&2; fail "stereo scenario"; }
grep -q 'menu halves differ' "$OUT/stereo.log" || { cat "$OUT/stereo.log" >&2; fail "no menu parallax"; }
grep -q 'fly halves differ' "$OUT/stereo.log" || { cat "$OUT/stereo.log" >&2; fail "no fly parallax"; }
[ -s "$OUT/shots-stereo/fly_stereo.png" ] || fail "stereo fly shot missing"
# HUD zero disparity: with a tiny eye baseline the two eyes see the same view; the top row
# strip (HUD over plain sky) must be pixel-identical in both halves.
rm -rf "$OUT/stereo-zero-base" "$OUT/shots-stereo-zero"; mkdir -p "$OUT/shots-stereo-zero"
STICKTIME_ZERO_IPD=1 "$SIM" --scenario "$MOD/test/scenario_stereo.lua" --base "$OUT/stereo-zero-base" \
    --size 1280x360 --ipd 0.000001 --png-dir "$OUT/shots-stereo-zero" > "$OUT/stereo-zero.log" 2>&1 || {
    cat "$OUT/stereo-zero.log" >&2; fail "stereo zero-disparity scenario"; }
grep -q 'HUD zero-disparity' "$OUT/stereo-zero.log" || { cat "$OUT/stereo-zero.log" >&2; fail "HUD zero-disparity check missing"; }
pass "stereo patch: both eyes render with parallax; HUD identical at zero disparity"

echo "== 4d. SBS eye containment: right-eye off-screen geometry must not spill into the left eye =="
rm -rf "$OUT/bleed" "$OUT/bleed-base"; mkdir -p "$OUT/bleed"
"$SIM" --scenario "$MOD/test/scenario_sbs_bleed.lua" --base "$OUT/bleed-base" --size 1280x360 --ipd 0.08 \
    --png-dir "$OUT/bleed" > "$OUT/bleed.log" 2>&1 || { cat "$OUT/bleed.log" >&2; fail "SBS bleed scenario"; }
grep -q 'SBS eye containment ok' "$OUT/bleed.log" || { cat "$OUT/bleed.log" >&2; fail "SBS bleed check missing"; }
pass "SBS eyes are contained: right-eye grid/geometry no longer spills into the left eye"

echo "== 4e. MCU temperature reader (DUSS7F log tail): parser + tail read =="
"$OUT/mcu_temp_test$EXE" || fail "mcu_temp_test"
pass "MCU temperature: DUSS7F real_soc/temperature parsing and 256 KiB tail read"

echo "== 5. ui config (TG_CONFIG_FILE): render_res, live stereo reload, stereo NV12 eyes =="
RUN="$TF/t5"
mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime" "$OUT/ui5" "$OUT/ster" \
    "$RUN/tgroot/data/tinkerglass/log" "$RUN/tgroot/data/tinkerglass/run"
export TG_RUN_ROOT="$RUN"
export TG_ROOT="$RUN/tgroot"
LOG5="$RUN/tgroot/data/tinkerglass/log/tinkerglass.log"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
CFG="$TF/sticktime.conf"
rm -f "$OUT"/ui5/*.ppm "$OUT"/ster/*.nv12 "$OUT/ui5.log"
printf 'render_res=640x360\nstereo=off\neye_sep=4\ninput_source=auto\n' > "$CFG"
export TG_CONFIG_FILE="$CFG"
"$REPLAY" --path "$SOCK" --duration 6 > "$OUT/replay5.log" 2>&1 &
RP=$!
sleep 0.3
# many TIMEOUT tokens: each key poll returns TG_UI_NONE without a key (the host loop paces)
T5=""; k=0; while [ $k -lt 400 ]; do T5="${T5}TIMEOUT,"; k=$((k + 1)); done
export TG_UI_KEYS="$T5"
export TG_UI_DUMP="$OUT/ui5/frame-%03d.ppm"
export TG_UI_STEREO_DUMP="$OUT/ster/f-%03d.nv12"
export STICKTIME_UI_SNAPSHOT_MS=400
export STICKTIME_UI_RUN_MS=6000
(
    sleep 1.4
    printf 'render_res=640x360\nstereo=sbs\neye_sep=4\ninput_source=auto\n' > "$CFG"
    sleep 1.8
    printf 'render_res=640x360\nstereo=off\neye_sep=4\ninput_source=auto\n' > "$CFG"
) &
"$UI" > "$OUT/ui5.log" 2>&1 || { cat "$OUT/ui5.log" >&2; fail "ui config run"; }
wait "$RP" || true
tail -6 "$OUT/ui5.log"
grep -q 'config: stereo=off eye_sep=4 render_res=640x360 input=auto' "$LOG5" || {
    cat "$LOG5" >&2; fail "ui did not read the initial config"; }
grep -q 'size 1280x360 sbs, ipd 0.080' "$LOG5" || { cat "$LOG5" >&2; fail "ui did not restart the sim in stereo"; }
grep -q 'stereo: two-plane 3D on (VOP0 + VOP1, 640x360 per eye)' "$LOG5" || {
    cat "$LOG5" >&2; fail "ui did not enable stereo"; }
grep 'started sticktime_sim' "$LOG5" | tail -1 | grep -q 'size 640x360 mono' || {
    cat "$LOG5" >&2; fail "ui did not return to mono after the live config change"; }
[ -s "$OUT/ui5/frame-000.ppm" ] || fail "no mono ui frame dumped"
"$PYTHON" - "$OUT/ster" <<'EOF' || fail "stereo NV12 eyes"
import glob, sys
S = 1280 * 720
files = sorted(glob.glob(sys.argv[1] + "/*.nv12"))
assert len(files) >= 1, "no stereo NV12 frames"
best = 0
for p in files:
    data = open(p, 'rb').read()
    assert len(data) == 2 * S * 3 // 2, (p, len(data))
    e0, e1 = data[:S * 3 // 2], data[S * 3 // 2:]
    best = max(best, sum(1 for i in range(S) if e0[i] != e1[i]))
    assert all(16 <= v <= 235 for v in e0[::1013])
assert best > 1000, best
print("stereo nv12 frames: %d, best luma difference: %d samples" % (len(files), best))
EOF
pass "ui reads the config, respawns the sim on live reloads (mono -> stereo -> mono), stereo NV12 eyes differ"

echo "== 5b. stereo overlays (no RC stream): banner duplicated to both eyes =="
RUN="$TF/t5b"
rm -rf "$RUN" "$OUT/sterover"; mkdir -p "$RUN/guerradr_sticktime" "$OUT/sterover" \
    "$RUN/tgroot/data/tinkerglass/log" "$RUN/tgroot/data/tinkerglass/run"
export TG_RUN_ROOT="$RUN" TG_ROOT="$RUN/tgroot" TG_CONFIG_FILE="$CFG"
LOG5B="$RUN/tgroot/data/tinkerglass/log/tinkerglass.log"
printf 'render_res=640x360\nstereo=sbs\neye_sep=4\ninput_source=auto\n' > "$CFG"
export TG_UI_STEREO_DUMP="$OUT/sterover/f-%03d.nv12"
export STICKTIME_UI_SNAPSHOT_MS=400
export STICKTIME_UI_RUN_MS=1600
"$UI" > "$OUT/ui5b.log" 2>&1 || { cat "$OUT/ui5b.log" >&2; fail "ui stereo overlay run"; }
tail -4 "$OUT/ui5b.log"
grep -q 'stereo: two-plane 3D on (VOP0 + VOP1, 640x360 per eye)' "$LOG5B" || {
    cat "$LOG5B" >&2; fail "stereo not enabled in overlay state"; }
N=$(ls "$OUT"/sterover/*.nv12 2>/dev/null | wc -l | tr -d ' ')
[ "$N" -ge 1 ] || fail "no overlay stereo NV12 frame dumped"
"$PYTHON" - "$OUT/sterover" <<'EOF' || fail "stereo overlay eyes"
import glob, sys
S = 1280 * 720
files = sorted(glob.glob(sys.argv[1] + "/*.nv12"))
assert len(files) >= 1, "no overlay stereo NV12 frames"
for p in files:
    data = open(p, 'rb').read()
    assert len(data) == 2 * S * 3 // 2, (p, len(data))
    e0, e1 = data[:S * 3 // 2], data[S * 3 // 2:]
    assert e0 == e1, "overlay eyes differ"
    assert any(v != 16 and v != 128 for v in e0[::409]), "overlay frame is blank"
print("stereo overlay frames: %d, both eyes identical (zero disparity)" % len(files))
EOF
pass "stereo overlay banner is identical in both eyes"

echo "== 5b2. real fps overlay: game Show FPS (StickTime.dat fps=1) draws the presented fps =="
RUN="$TF/t5f"
rm -rf "$RUN" "$OUT/sterfps"; mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime/sd/SCRIPTS/TOOLS" "$OUT/sterfps" \
    "$RUN/tgroot/data/tinkerglass/log" "$RUN/tgroot/data/tinkerglass/run"
export TG_RUN_ROOT="$RUN" TG_ROOT="$RUN/tgroot" TG_CONFIG_FILE="$CFG"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
LOG5F="$RUN/tgroot/data/tinkerglass/log/tinkerglass.log"
printf 'render_res=640x360\nstereo=sbs\neye_sep=4\ninput_source=auto\n' > "$CFG"
printf 'FPVSIM2 lay=3 fps=1\n' > "$RUN/guerradr_sticktime/sd/SCRIPTS/TOOLS/StickTime.dat"
"$REPLAY" --path "$SOCK" --duration 2 > "$OUT/replay5f.log" 2>&1 &
RP=$!
sleep 0.3
export TG_UI_STEREO_DUMP="$OUT/sterfps/f-%03d.nv12"
export STICKTIME_UI_SNAPSHOT_MS=200
export STICKTIME_UI_RUN_MS=1300
"$UI" > "$OUT/ui5f.log" 2>&1 || { cat "$OUT/ui5f.log" >&2; fail "ui fps overlay run"; }
wait "$RP" || true
grep -q 'stereo: two-plane 3D on' "$LOG5F" || { cat "$LOG5F" >&2; fail "stereo not enabled for fps overlay test"; }
"$PYTHON" - "$OUT/sterfps" <<'EOF' || fail "fps overlay"
import glob, sys
S = 1280 * 720
files = sorted(glob.glob(sys.argv[1] + "/*.nv12"))
assert len(files) >= 1, "no NV12 frames"
found = 0
for p in files:
    data = open(p, 'rb').read()
    assert len(data) == 2 * S * 3 // 2, (p, len(data))
    e0, e1 = data[:S * 3 // 2], data[S * 3 // 2:]
    # the overlay box sits at the bottom centre of each eye (y 670..706 for 1280x720; width follows
    # the digit count). Its pixels are exactly 16 (box) or 235 (glyphs); outside it the two eyes
    # legitimately differ by parallax, so compare only those overlay pixels.
    def overlay(e):
        pts = {}
        for y in range(660, 712):
            base = y * 1280
            for x in range(570, 710):
                v = e[base + x]
                if v in (16, 235):
                    pts[(x, y)] = v
        return pts
    p0, p1 = overlay(e0), overlay(e1)
    dark = sum(1 for v in p0.values() if v == 16)
    bright = sum(1 for v in p0.values() if v == 235)
    if dark >= 500 and bright >= 80:
        assert p0 == p1, "fps overlay differs between the eyes"
        found += 1
assert found >= 1, "no frame had the fps overlay box in both eyes"
print("fps overlay present in %d of %d stereo frames, identical in both eyes" % (found, len(files)))
EOF
pass "real fps overlay: drawn at the bottom centre of both eyes when Show FPS is on"

echo "== 5c. config: render_res=960x540 reaches the sim =="
RUN="$TF/t5c"
rm -rf "$RUN" "$OUT/ui5c"; mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime" "$OUT/ui5c" \
    "$RUN/tgroot/data/tinkerglass/log" "$RUN/tgroot/data/tinkerglass/run"
export TG_RUN_ROOT="$RUN" TG_ROOT="$RUN/tgroot"
LOG5C="$RUN/tgroot/data/tinkerglass/log/tinkerglass.log"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
printf 'render_res=960x540\nstereo=off\neye_sep=4\ninput_source=elrs_wifi\n' > "$CFG"
"$REPLAY" --path "$SOCK" --duration 4 > "$OUT/replay5c.log" 2>&1 &
RP=$!
sleep 0.3
export TG_UI_DUMP="$OUT/ui5c/frame-%03d.ppm"
unset TG_UI_STEREO_DUMP
export STICKTIME_UI_SNAPSHOT_MS=300
export STICKTIME_UI_RUN_MS=2200
"$UI" > "$OUT/ui5c.log" 2>&1 || { cat "$OUT/ui5c.log" >&2; fail "ui render_res run"; }
wait "$RP" || true
tail -4 "$OUT/ui5c.log"
grep -q 'config: stereo=off eye_sep=4 render_res=960x540 input=elrs_wifi' "$LOG5C" || {
    cat "$LOG5C" >&2; fail "config not read for render_res/input_source"; }
grep -q 'size 960x540 mono, ipd 0.000, input elrs_wifi' "$LOG5C" || {
    cat "$LOG5C" >&2; fail "render_res=960x540 not passed to the sim"; }
"$FREAD" "$RUN/guerradr_sticktime/frame" > /dev/null 2>&1 || true
[ -s "$OUT/ui5c/frame-000.ppm" ] || fail "no frame at 960x540"
pass "config: render_res=960x540 and input_source reach the sim"

echo "== 5d. config: render_res=auto -> 960x540 mono, 1280x720 per eye in stereo =="
RUN="$TF/t5d"
rm -rf "$RUN" "$OUT/ui5d"; mkdir -p "$RUN/guerradr_elrs_joy" "$RUN/guerradr_sticktime" "$OUT/ui5d" \
    "$RUN/tgroot/data/tinkerglass/log" "$RUN/tgroot/data/tinkerglass/run"
export TG_RUN_ROOT="$RUN" TG_ROOT="$RUN/tgroot"
LOG5D="$RUN/tgroot/data/tinkerglass/log/tinkerglass.log"
SOCK="$RUN/guerradr_elrs_joy/stream.sock"
printf 'render_res=auto\nstereo=off\neye_sep=4\ninput_source=auto\n' > "$CFG"
"$REPLAY" --path "$SOCK" --duration 6 > "$OUT/replay5d.log" 2>&1 &
RP=$!
sleep 0.3
unset TG_UI_DUMP TG_UI_STEREO_DUMP
export STICKTIME_UI_SNAPSHOT_MS=300
export STICKTIME_UI_RUN_MS=4200
(
    sleep 1.6
    printf 'render_res=auto\nstereo=sbs\neye_sep=4\ninput_source=auto\n' > "$CFG"
) &
"$UI" > "$OUT/ui5d.log" 2>&1 || { cat "$OUT/ui5d.log" >&2; fail "ui auto resolution run"; }
wait "$RP" || true
tail -4 "$OUT/ui5d.log"
grep -q 'config: stereo=off eye_sep=4 render_res=auto input=auto -> sim --size 960x540' "$LOG5D" || {
    cat "$LOG5D" >&2; fail "render_res=auto did not select 960x540 mono"; }
grep -q 'size 960x540 mono' "$LOG5D" || { cat "$LOG5D" >&2; fail "auto mono sim not 960x540"; }
grep -q 'config: stereo=sbs eye_sep=4 render_res=auto input=auto -> restarting sim' "$LOG5D" || {
    cat "$LOG5D" >&2; fail "render_res=auto did not accept the live stereo switch"; }
grep -q 'size 2560x720 sbs, ipd 0.080' "$LOG5D" || { cat "$LOG5D" >&2; fail "auto stereo sim not 2560x720"; }
grep -q 'stereo: two-plane 3D on (VOP0 + VOP1, 1280x720 per eye)' "$LOG5D" || {
    cat "$LOG5D" >&2; fail "auto stereo did not enable stereo at 1280x720 per eye"; }
pass "config: render_res=auto = 960x540 mono / 1280x720 per eye stereo (live reload)"

unset TG_CONFIG_FILE TG_UI_DUMP TG_UI_STEREO_DUMP TG_ROOT
echo "all sticktime host tests passed"
