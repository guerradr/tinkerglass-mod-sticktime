# Vendored Tinkergarten UI toolkit (tgkit) — provenance and local changes

Source: the Tinkergarten checkout at `vendor/tinkerglass` (repository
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

## Local changes (all in `ui.c`)

1. **NEON `to_nv12()`** — the device BGRA -> NV12 conversion now has an AArch64 NEON path
   (`#if defined(__aarch64__) && defined(__ARM_NEON)`, `ld4` + `umull`/`mlal` + `sqxtun`).
   The arithmetic is identical to the original scalar loop (BT.709 limited range, 2x2 chroma
   average), which is kept as the fallback for host and other targets.
2. **`rgb565_to_nv12()` and `tg_ui_present_rgb565()`** — direct presentation of a small RGB565
   frame into the video-plane slot, skipping the 1920x1080 BGRA canvas (the canvas round trip —
   8.3 MB write then read — is the real cost on the goggles: ~23-33 ms per frame). Luma comes
   from a 64K LUT (same formula as `to_nv12`), chroma from a 64K U/V LUT of the source pixel at
   each 2x2 output block (nearest neighbour), written straight into `ui->va[slot]` and pushed
   with the same slot / `push_frame` logic as `tg_ui_present()`. The host build has a stub that
   returns -1, so host tests keep using the canvas path and `TG_UI_DUMP`.

The extension is used only by `src/ui_main.c` (through an `extern` declaration there; `tg_ui.h`
is unchanged): normal frames (RC link ok) use `tg_ui_present_rgb565`, while the FAILSAFE /
WAITING FOR RC STREAM overlay states keep using the canvas path (`to_nv12` + banner).

Measured on the Goggles 3 (firmware 01.00.1600): the toolkit's canvas `tg_ui_present()` takes
~29-34 ms per 1080p frame (its scalar conversion ~26 ms, NV12 copy ~3 ms); with the direct path
present drops to ~7 ms and the UI presents at 58-60 fps while the sim runs 60 Hz.

Upstreaming this converter to the Tinkergarten toolkit is a possible later contribution; once a
released toolkit includes an equivalent, the mod can drop this folder and go back to
`"use": ["ui"]`.
