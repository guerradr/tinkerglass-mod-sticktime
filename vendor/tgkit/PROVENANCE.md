# Vendored Tinkerglass UI toolkit (tgkit) - provenance and local changes
Source: the Tinkerglass checkout at `vendor/tinkerglass` (repository
<https://github.com/tinkerglass-org/tinkerglass>), commit
`63d0d18d4b74dd62e8d30a77ecb0de7f078c8d91`, SDK 1.6.0 (Goggles 3 / `zv902`, firmware 01.00.1600).
License: AGPL-3.0-or-later (the repository root `LICENSE`; every file keeps its upstream SPDX
header). This is the same license as the mod's `sticktime_ui` program, which links these files.
Files copied here:
- `device/lib/ui/ui.c`, `draw.c`, `ui_internal.h`, `tg_ui.h`, `icons.h`
- `device/runtime/common/tgc.c`, `tgc.h` (helpers used by ui.c)
- `device/sdk/tg_palette.h`, `tg_popup.h` (included by tg_ui.h / ui_internal.h)
The mod no longer uses `"use": ["ui"]` in `mod.json`; `sticktime_ui` compiles these copies
instead, so the local changes below are part of the binary. Everything else (lease, keys,
popups, drawing, state files, the `-DTG_HOST` test path) is the unmodified upstream code.
Only `ui.c` and `ui_internal.h` differ from the pinned upstream commit; `draw.c`, `tg_ui.h`,
`icons.h`, `tgc.c`, `tgc.h`, `tg_palette.h` and `tg_popup.h` are byte-identical copies, and
`local-changes.patch` in this directory is the complete unified diff of the two changed files
against that commit (`diff -u` with upstream `device/lib/ui/`).

## Local changes (in `ui.c` and `ui_internal.h`)
1. **NEON `to_nv12()`** - the device BGRA -> NV12 conversion has an AArch64 NEON path
   (`#if defined(__aarch64__) && defined(__ARM_NEON)`, `ld4` + `umull`/`mlal` + `sqxtun`).
   The arithmetic is identical to the scalar loop (BT.709 limited range, 2x2 chroma average),
   which is kept as the fallback for host and other targets. It only serves the canvas path
   (overlay banners).
2. **Direct RGB565 -> NV12 presenter** (`rgb565_to_nv12()`, `tg_ui_present_rgb565()`) - a small
   RGB565 frame goes straight into the 1920x1080 NV12 video-plane slot, skipping the BGRA canvas
   (the canvas round trip - 8.3 MB write then read - costs ~20-29 ms of DRAM traffic on the
   goggles). Luma comes from a 64K LUT (`g_ylut`), chroma from a 64K U/V LUT (`g_uvlut`) of the
   source pixel at each 2x2 output block (nearest neighbour), with 3x3/2x2/1x1 fast paths and a
   generic map path, written into `ui->va[slot]` and pushed with the same slot / `push_frame`
   logic as `tg_ui_present()`.
3. **Stereo 3D two-plane path** (`tg_ui_stereo_enable`, `tg_ui_stereo_disable`,
   `tg_ui_present_rgb565_stereo`, `tg_ui_present_stereo_canvas`, `tg_ui_reset_stale_3d`,
   `rgb565_to_nv12_eye`, `downscale_1080_to_nv12_720`, `on_pop` also clears the stereo slots) -
   the two-plane scheme of Riebart/tinkerglass-mod-stereodoom (PR #1, `feat/stereo-3d`) and
   `vendor/tinkerglass/mods/pcdisplay/bridge/dispout.c`: VOP0 keeps the left eye, VOP1
   (`duss_hal_display_open(dev, &disp, 1)`) gets VIDEO0 for the right eye, each with 3
   1280x720 NV12 frames (stride 1280) allocated in the UI's ION client (`sdesc`/`sva`/
   `sbusy` in `tg_ui`, fields in `ui_internal.h`), and VOP0 is switched with
   `duss_hal_display_timing_set {1901, 0, 0}`. This is an experimental DJI display HAL path
   outside the documented `tg_ui` API; stereo is off by default and the HAL timing calls only
   run after `tg_ui_stereo_enable()` succeeds (mono never switches timing). The mod manifest
   (`mod.json`) discloses the HAL use, the timing values and the guard. The SBS frame (2 * eye
   width) has each eye converted by `rgb565_to_nv12_eye()` (same LUTs; 2x2/1x1/4x4 fast paths
   and generic map) and pushed to its VOP. On a live switch back to 2D the timing is restored
   and blending re-enabled on VOP0 (VOP1 stays acquired so a re-enable reuses it); on
   `tg_ui_close` (normal exit and the SIGTERM/SIGINT key loop) `tg_ui_stereo_close()` also
   releases the VOP1 plane. In both cases VOP0's timing is restored (`2011`, verified via
   `/proc/display/timing`, falling back to `{0,0,0}`) and blending is re-enabled on VOP0 for 2D
   frames. At startup `tg_ui_reset_stale_3d()` reads `/proc/display/timing` and only if a
   SIGKILLed stereo session left VOP0 on 1901 forks a short-lived child that resets it to 2D
   timing; that child clears `LD_PRELOAD` before touching the HAL. In addition,
   `tg_ui_install_timing_guard()` is called from `src/ui_main.c` only when `stereo=sbs` is
   configured (before `tg_ui_open` at startup, or once when a live config change switches from
   mono to sbs, before the sim restarts and stereo timing is enabled), so mono sessions start no
   guard process. It forks a detached guard process that holds the read end of an `O_CLOEXEC`
   pipe whose write end the UI keeps; the child calls `setsid()`, clears `LD_PRELOAD` (as does
   `tg_ui_reset_stale_3d`'s child) and closes inherited fds before touching the HAL. If
   `sticktime_ui` dies without restoring the timing (SIGKILL, crash, tgd stop), the pipe closes
   and the guard restores VOP0 to 2D timing 2011 (fallback `{0,0,0}`) through the HAL and logs
   `timing guard: parent gone, restored 2D timing (2011)`; `tg_ui_close()` restores the timing
   first and then closes the write end, so the guard sees 2D and exits. The host build stubs the
   guard.
   `tg_ui_present_stereo_canvas()` sends the
   1920x1080 canvas (FAILSAFE / WAITING FOR RC STREAM banners, "Starting...", simulator-stopped
   message) to both VOPs identically (zero disparity). Letting `tg_ui_stereo_enable` fail
   (no HAL timing symbol, allocation/acquire/timing error) leaves the app in 2D (logged once).
   The HAL `timing_set` symbol is loaded optionally by `hal_load()`.
4. **Real FPS overlay** (`tg_ui_set_fps`, `fps_glyph`, `fps_draw_nv12`, `show_fps`/`fps_val`
   fields in `ui_internal.h`, called from `tg_ui_present_rgb565`, `tg_ui_present_rgb565_stereo`
   and the host stereo dump) - the game's **Show FPS** setting is read by `src/ui_main.c`
   (`game_show_fps()` from `StickTime.dat`, `fps=1`) and the UI counts actually presented
   fast-path frames over 500 ms windows; "N fps" is drawn as 3x5 pixel glyphs in a dark box at
   the bottom centre of the 1920x1080 mono NV12 plane or of both 1280x720 stereo eye planes.
   It is hidden/reset while the FAILSAFE / WAITING FOR RC STREAM canvas overlay shows and on a
   sim respawn. NV12 layout: the box sets luma 16 and the glyph pixels 235; the chroma box is
   neutral (U=V=128) at **byte offset bx..bx+bw** of each chroma row (interleaved U/V bytes
   map 1:1 to luma x, not bx/2 - writing at bx/2 painted a grey patch left of centre on the
   grass; fixed and covered by `nv12_test` and `sim_host_test.sh` 5b2). Follow-up fix after a
   thin grey line was still visible on the goggles left of the box: the dark luma box now has
   a 2 px margin around the chroma box, so chroma-upsampling bleed/shift at the box edge lands
   on dark luma instead of the scene beside the box.
5. **Host test support** - the host build's stereo entry points run the real converters into
   memory and (when `TG_UI_STEREO_DUMP` is set to a `printf` pattern) dump one frame = eye 0
   then eye 1, each 1280*720*3/2 bytes of NV12 Y then UV, for host tests; the mono/stereo
   converters are also exercised directly by `sticktime/test/nv12_test.c` (which includes
   `ui.c`). `tg_ui_present_rgb565` still returns -1 on the host build, so the
   existing canvas/TG_UI_DUMP host tests are unchanged.

(A presenter anti-aliasing `aa_mode` - `soften`/`ysmooth` - was prototyped here and removed
again: on the goggles the visual gain was negligible while stereo 640x360 dropped from ~59 fps
to 39 fps / 7.4 fps; see `STATUS.md` and `DECISIONS.md`.)

The stereo extensions are used only by `src/ui_main.c` (through `extern` declarations there;
`tg_ui.h` is unchanged). Normal frames (no FAILSAFE / NO_RC flag) use the RGB565 presenter(s);
the FAILSAFE / WAITING FOR RC STREAM overlay states keep the canvas path (`to_nv12` + banner in
2D, `downscale_1080_to_nv12_720` copied to both planes in stereo).

Measured on the Goggles 3 (firmware 01.00.1600): mono 640x360 canvas `tg_ui_present()` ~29-34 ms
(scalar 1080p conversion ~26 ms, NV12 copy ~3 ms) vs ~7 ms direct present, UI 58-60 fps. Stereo
device numbers: see `sticktime/README.md` "Performance" and `STATUS.md`.

Upstreaming these converters to the Tinkerglass toolkit is a possible later contribution; once
a released toolkit includes an equivalent, the mod can drop this folder and go back to
`"use": ["ui"]`.
