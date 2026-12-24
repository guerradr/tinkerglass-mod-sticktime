#!/bin/sh
# Build sticktime_sim and its host test tools natively (MSYS2 or Linux; not w64devkit: the sim
# uses POSIX sockets, mmap and the Lua POSIX layer).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
MOD="$ROOT/sticktime"
CC=${CC:-gcc}
OUT=${OUT:-$ROOT/build/sticktime-host}
EXE=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) EXE=.exe ;; esac
mkdir -p "$OUT"

V="$MOD/vendor/sticktime-pi/host"
CFLAGS="-std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-format
  -DSTP_VERSION=\"sticktime-gt-0.2.2\"
  -DLUA_32BITS -DLUA_FLOORN2I=1 -DLUA_COMPAT_5_2 -DLUA_USE_POSIX
  -I$V/third_party/lua -I$V/third_party -I$V/src -I$MOD/src"
# shellcheck disable=SC2086
LIBS="-lm -lpthread"

LUA="lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable ltm
  lundump lvm lzio lauxlib lbaselib lbitlib lcorolib ldblib liolib lmathlib loslib lstrlib ltablib lutf8lib loadlib linit"

SIM_SRC=""
for f in app etx font gpu input lcd nav par plat scenario settings sys video video_png host; do
  SIM_SRC="$SIM_SRC $V/src/$f.c"
done
for f in $LUA; do SIM_SRC="$SIM_SRC $V/third_party/lua/$f.c"; done
for f in main sim_shm input_tg input_dji rc_input keys_sock video_tg assets assets_embed; do
  SIM_SRC="$SIM_SRC $MOD/src/$f.c"
done

echo "== cc sticktime_sim =="
# shellcheck disable=SC2086
$CC $CFLAGS -o "$OUT/sticktime_sim$EXE" $SIM_SRC $LIBS
echo "built $OUT/sticktime_sim$EXE"

TG=${TG_CHECKOUT:-$ROOT/vendor/tinkerglass}
echo "== cc sticktime_ui (host, -DTG_HOST) =="
"$CC" -DTG_HOST -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -std=gnu11 \
  -I "$TG/device/sdk" -I "$TG/device/runtime/common" -I "$MOD/src" -I "$MOD/vendor/tgkit" \
  -o "$OUT/sticktime_ui$EXE" "$MOD/src/ui_main.c" "$MOD/src/tg_config.c" "$MOD/src/mcu_temp.c" \
  "$MOD/vendor/tgkit/ui.c" "$MOD/vendor/tgkit/draw.c" "$MOD/vendor/tgkit/tgc.c" -lm -lpthread -ldl
echo "built $OUT/sticktime_ui$EXE"

echo "== cc host test tools =="
TFLAGS="-std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter -I$MOD/src -I$V/src"
# shellcheck disable=SC2086
$CC $TFLAGS -o "$OUT/input_tg_test$EXE" "$MOD/test/input_tg_test.c" "$MOD/src/input_tg.c" "$V/src/input.c" $LIBS
$CC $TFLAGS -o "$OUT/stream_replay$EXE" "$MOD/test/stream_replay.c" $LIBS
$CC $TFLAGS -o "$OUT/frame_read$EXE" "$MOD/test/frame_read.c" $LIBS
$CC $TFLAGS -o "$OUT/key_send$EXE" "$MOD/test/key_send.c" $LIBS
$CC $TFLAGS -o "$OUT/mcu_temp_test$EXE" "$MOD/test/mcu_temp_test.c" "$MOD/src/mcu_temp.c"
$CC -DTG_HOST -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -std=gnu11 \
  -I "$TG/device/sdk" -I "$TG/device/runtime/common" -I "$MOD/vendor/tgkit" \
  -o "$OUT/nv12_test$EXE" "$MOD/test/nv12_test.c" \
  "$MOD/vendor/tgkit/draw.c" "$MOD/vendor/tgkit/tgc.c" -lm -lpthread -ldl
echo "built host test tools in $OUT"
