# StickTime for the DJI Goggles 3 (Tinkerglass mod `guerradr_sticktime`)

<p align="center">
  <img src="images/sticktime-logo.webp" alt="StickTime — FPV simulator for DJI Goggles 3" width="420">
</p>

**StickTime** is the 3D FPV simulator **created and designed by
[juricabi](https://github.com/juricabi)** — running full screen on the DJI Goggles 3, flown
with your own ExpressLRS radio through the **ELRS Joy** mod's RC stream.

This mod packages juricabi's [StickTime Pi](https://github.com/juricabi/sticktime-pi) C host
(EdgeTX Lua API, RGB565 renderer, Lua 5.3) and the
[StickTime](https://github.com/juricabi/sticktime) v1.11.0 Lua game (plus a small local stereo
patch, see `vendor/PROVENANCE.md`) and wires it into Tinkerglass's full-screen app lifecycle.
All credit for StickTime's design, game and simulation belongs to juricabi — see
[Credits](#credits).

> **Safety:** your radio keeps transmitting your sticks while the simulator runs. Unplug the
> quad's battery or switch the RF module off (or take the props off) before flying the sim.

## Quick start — fly it on your Goggles 3

<p align="center">
  <a href="images/sticktime-release-clip.mp4"><img src="images/sticktime-release-clip-poster.jpg" alt="Play the 20-second StickTime on Goggles 3 release clip" width="220"></a><br>
  <em><a href="images/sticktime-release-clip.mp4">▶ 20-second release clip</a></em>
</p>

![Connection map: your radio and ELRS TX module join the goggles' 2.4 GHz hotspot; Network, ELRS Joy and StickTime pass the sticks to the simulator](images/sticktime-connection-map.png)

> **Dev preview:** StickTime **0.2.2** and ELRS Joy **0.1.2** are attested and trusted, but the
> public `tinkerglass.org/app` site is still 0.4.0 and does not include the marketplace yet.
> Until 0.5.0 is live there, use the 0.5.0 dev web app: install Node.js 24+, run
> `npm install -g tinkerglass@latest` then `tg web`, and open `http://localhost:5199/app/`.

> **Safety:** props off or the quad's battery unplugged — your radio still moves the sticks.

1. **Install** — in Tinkerglass 0.5+ (dev web app above) connect the Goggles 3 over USB-C, tick
   **Network**, **ELRS Joy** and **StickTime** under *Available mods*, then **Preview → Install**.
2. **Goggles hotspot** — open **Mods → Network**: Mode **Hotspot**, **5 GHz hotspot OFF** (2.4 GHz
   only), channel 6, your own hotspot name and password (at least 8 characters), then switch
   **Network ON** on the goggles (`192.168.4.1`).
3. **ELRS TX module** — on the radio: **ExpressLRS → WiFi Connectivity → Enable WiFi**. Join
   `ExpressLRS TX` (password `expresslrs`) with a phone/laptop, open `http://10.0.0.1` → **WiFi**
   tab, and enter the goggles hotspot name and password.
4. **ELRS Joy ON** — on the goggles: **Mods → ELRS Joy → ON**. Wait for the green
   **ACTIVE 250 Hz** status (leave `target_ip` empty for discovery).
5. **StickTime** — close **ELRS Sticks** (one stream client at a time!), then
   **Mods → StickTime → Open** and fly. Goggle joystick = menus, sticks = quad, long BACK = exit.

**Full step-by-step guide, diagrams and troubleshooting: [TUTORIAL.md](TUTORIAL.md).**

## Screenshots

![StickTime on the DJI Goggles 3 — race start](images/sticktime-gameplay-1.png)

<p align="center">
  <img src="images/sticktime-gameplay-2.png" alt="StickTime gameplay — gate ahead" width="49%">
  <img src="images/sticktime-menu.png" alt="StickTime menu" width="49%">
</p>

### In-goggles gameplay at 60 fps

<p align="center">
  <img src="images/sticktime-gameplay.gif" alt="In-goggles StickTime gameplay captured from the 60 fps render" width="640">
</p>

A short capture from the goggles' mono standard (960×540 game render, presented at ~59–60 fps
on the Goggles 3; the GIF is a 30 fps preview of the 60 fps recording).

## Requirements

- Goggles 3 (`zv902`), firmware `01.00.1600` (or newer), Tinkerglass with SDK 1.6.0
  (0.5.0 or newer).
- The **Network** mod (official Tinkerglass mod) to run the goggles' 2.4 GHz Wi-Fi hotspot, and an
  ExpressLRS TX module with Wi-Fi (**ESP32**-based, ExpressLRS **3.4 or newer**), joined to that
  hotspot. See [TUTORIAL.md](TUTORIAL.md) for the full network and module setup.
- The **ELRS Joy** mod (`guerradr_elrs_joy` >= 0.1.0), switched **On** (Mods > ELRS Joy).
- The **ELRS Sticks** viewer (or any other stream client) must be **closed**: ELRS Joy serves
  one stream client at a time.

## Use it

1. Turn on the goggles hotspot (`Goggles3-ELRS`, 2.4 GHz) and make sure the ELRS TX module is
   connected to it. Turn the **ELRS Joy** switch on; wait for `ACTIVE 250 Hz`.
2. Mods > **StickTime** > **Open**. The simulator starts and shows the StickTime menu.
3. Flight: the ELRS sticks (CH1 roll, CH2 pitch, CH3 throttle, CH4 yaw; CH9..CH16 switches)
   fly the quad and can also drive StickTime's stick menus. The goggle joystick
   (up/down/left/right, OK = press, BACK) sends ENTER / EXIT / NEXT / PREV to the game.
4. **FAILSAFE**: when the RC link drops (ELRS Joy reports `link_ok = 0` or the snapshot is older
   than 150 ms) the throttle is cut, the sticks center and a red **FAILSAFE** banner shows. When
   the link comes back the simulator continues; move the throttle/sticks deliberately.
5. Leave with a long BACK (or the stop signal): the simulator process is stopped and the stock
   UI returns.

If ELRS Joy is Off the screen shows **WAITING FOR RC STREAM** over the game; turn ELRS Joy on
(or close ELRS Sticks) and it recovers by itself.

### Mod settings (config)

The settings panel's config (`$TG_CONFIG_FILE`) is re-read every 500 ms while StickTime runs;
any change restarts the simulator with the new arguments:

| Key | Values (default) | Effect |
|---|---|---|
| `stereo` | `off`, `sbs` (`off`) | `sbs`: stereoscopic 3D. The game renders left/right eyes side by side; the UI uses the experimental display HAL path (outside the documented `tg_ui` API) to put the left eye on VOP0 and the right eye on VOP1 with display timing 1901 (1280x720 per eye). Off by default; falls back to mono if the display setup fails. The 2D timing is restored on exit, and by a stereo-only timing guard if the UI process dies. |
| `eye_sep` | 1..10 (`4`) | Eye separation in 3D: virtual baseline 0.02 m per step (4 = 0.08 m). |
| `render_res` | `auto`, `640x360`, `960x540`, `1280x720`, `1920x1080` (`auto`) | Per-eye render size (mono: frame size). **`auto` = 960x540 in 2D and 1280x720 per eye in 3D** - the measured standards (mono 960x540 ~57-59 fps at 2x2; stereo 1280x720 ~31-40 fps at 1:1). Explicit: 640x360 = 3x upscale mono / 2x2 per stereo eye (~60 fps, the only stereo size that holds 60), 960x540 = 2x2 mono (stereo is a slow 4:3 upscale), 1280x720 = 1.5x mono / 1:1 per stereo eye, 1920x1080 = native mono 1:1 (very heavy in stereo). A change restarts the sim. |
| `input_source` | `auto`, `elrs_wifi`, `dji_rc` (`auto`) | RC input backend. `auto`/`elrs_wifi` read the ELRS Joy stream socket; `dji_rc` is a stub (untested on RC 3 hardware, no sticks yet). |

The game's **Show FPS** setting now controls a real presented-fps counter at the bottom centre
of the screen, drawn by the UI presenter over every fast-path frame (identical in both stereo
eyes); the game's own FPS text is removed from the Lua patch (see `vendor/PROVENANCE.md`). It
is hidden in the FAILSAFE / WAITING FOR RC STREAM overlay states and reset on a sim respawn.

Settings: `run/guerradr_sticktime/sticktime.txt` is the StickTime Pi settings file (channel
order, invert, stick menus, drawing threads, font class, …); it is created on first start.
The game's own menu holds the quad, track, rates, sound/battery and detail settings. Saves,
custom tracks (`StickTimeTracks/`) and ghosts live in the mod's run directory
(`run/guerradr_sticktime/sd/SCRIPTS/TOOLS/`).

Known limitation (beta): while StickTime owns the display and the goggle keys, the stock
firmware's record/snapshot button cannot be reached.

## Install

- From the Tinkerglass web app's marketplace (**0.5.0 or newer**): select **Network** (official
  mod), **ELRS Joy** and **StickTime** under *Available mods*, then **Preview** and **Install**.
  All three are trusted: the maintainers attested `guerradr_elrs_joy` v0.1.2 and
  `guerradr_sticktime` v0.2.2 after review in
  [tinkerglass-org/tinkerglass-mods](https://github.com/tinkerglass-org/tinkerglass-mods)
  (issues #23/#48 and #38). While the public `tinkerglass.org/app` site is still 0.4.0, start the
  0.5.0 dev web app (`npm install -g tinkerglass@latest`, then `tg web`, open
  `http://localhost:5199/app/`) — see [TUTORIAL.md](TUTORIAL.md).
- The release asset is `tinkerglass-mod.zip`, built by the repository's workflow
  (`.github/workflows/ci.yml`, the shared `tinkerglass/…/mod-release.yml`) from the current release tag `v0.2.3` (0.2.0 added stereo 3D, the resolution ladder with auto
  standards, the real FPS counter and the RC input selector; 0.2.1 hardened it after the first
  review: RAM-backed shared-memory frame transport, a timing guard for abnormal UI exits, a
  0600 key socket, dead-code stripping, and toolkit/asset audit files; 0.2.2 adds the MCU
  temperature readout and fixes the stereo overlay/banner path, which squeezed both eyes into
  one picture on screen; 0.2.3 addresses the second review: full manifest disclosure of the
  stereo display HAL use, the battery-MCU system-log read and the timing guard, and the guard
  now starts only in stereo mode and clears `LD_PRELOAD`).

## Layout

```
mod.json             schema 3: id guerradr_sticktime, requires guerradr_elrs_joy >= 0.1.0
src/main.c           sticktime_sim entry (GPL-2.0-only): base/run paths, assets, frame loop
src/input_tg.c/.h    ELRS Joy stream client: 84-byte ELRJ records (ABI v1) -> mixer source
src/rc_input.c/.h    RC input selector (auto / elrs_wifi / dji_rc)
src/input_dji.c/.h   DJI RC 3 backend stub (neutral, link_ok 0; research notes in input_dji.c)
src/video_tg.c/.h    video backend "tg": RGB565 frame + header in the shared-memory fd from
                     the UI on device (frame file fallback for host tests / direct runs)
src/sim_shm.c/.h     frame buffer mapping (RAM-backed shared-memory fd or file) + header publication
src/keys_sock.c/.h   key socket server for sticktime_ui (one byte per key, mode 0600)
src/assets.c/.h      extracts the embedded game files and fonts to the base dir
src/assets_embed.c   generated by tools/embed_assets.py (game Lua + Roboto fonts);
                     `tools/embed_assets.py --check` verifies it matches assets/sd and the fonts
src/frame_abi.h      ABI between sticktime_sim and sticktime_ui (CC0; optional frame-fd env)
src/tg_config.c/.h   mod config reader ($TG_CONFIG_FILE: stereo, eye_sep, render_res,
                     input_source) for sticktime_ui
src/mcu_temp.c/.h    battery pack MCU temperature from /blackbox/system/system.log
                     (DUSS7F, 256 KiB tail; parsing rules mirror flightdeck_metrics.c, AGPL)
src/ui_main.c        sticktime_ui (AGPL-3.0-or-later): full-screen tg_ui app, allocates the
                     RAM-backed frame buffer and spawns/restarts the sim from the config,
                     forwards keys, shows the direct RGB565 frames and the stereo two-plane path
                     (overlay banners on the canvas), counts presented frames for the real FPS
                     counter (game Show FPS setting -> tg_ui_set_fps)
vendor/sticktime-pi/ pinned StickTime Pi C host (GPL-2.0-only, see vendor/PROVENANCE.md)
vendor/sticktime/    pinned StickTime license and stereo.patch (the game patch diff)
vendor/tgkit/        pinned Tinkerglass UI toolkit (AGPL-3.0-or-later) with local changes
                     (ui.c and ui_internal.h only): the direct RGB565 -> NV12 presenter, the
                     stereo two-plane path, the FPS overlay box and the timing guard. The full
                     diff against the pinned upstream commit is
                     vendor/tgkit/local-changes.patch (see vendor/tgkit/PROVENANCE.md)
assets/sd/SCRIPTS/TOOLS/  StickTime.lua (v1.11.0 + stereo patch + game FPS draw removed) + StickTimeTracks/ + StickTimeGhosts/
test/                host tests (build_host.sh, sim_host_test.sh, nv12_test.c, scenarios, tools)
images/              logo, screenshots and the 60 fps gameplay GIF for the README / marketplace
```

### How the two programs talk

- `sticktime_ui` (AGPL) is the only menu entry. It reads `$TG_CONFIG_FILE` (defaults: stereo
  off, 640x360) and starts `sticktime_sim` (GPL, **no `use`**, links no SDK code) next to itself
  with `--base <run dir> --video tg --size <WxH> --input <source>` (stereo: `--size
  2*eye_w x eye_h --ipd <metres>`), takes the screen with `tg_ui_open("sticktime")`, and
  stops / restarts the sim on exit or config changes (`SIGTERM`, then `SIGKILL`).
- Sim -> UI: **RAM-backed shared-memory frame buffer** (no flash writes). On the device
  `sticktime_ui` creates an anonymous memfd sized for the frame (per-eye mono, side-by-side
  stereo; fallback: an unlinked file on the `/dev/shm` or `/tmp` tmpfs), maps it and passes the
  fd to `sticktime_sim` as `ST_FRAME_FD_NUM` with `STICKTIME_FRAME_FD` set in the child's
  environment; the sim maps the same fd. The buffer is a 40-byte header (magic `STFM`,
  version 1, width, height, RGB565, seq, flags, stamp_us) + `width*height` RGB565 pixels.
  Header flags: `1` link ok, `2` failsafe, `4` no RC stream, `8` game error visible, `16`
  stereo SBS frame (left eye in `[0, w/2)`, right eye in `[w/2, w)`; additive after v0.1.0).
  Host tests and direct `sticktime_sim --video tg` runs without that environment variable still
  use a frame file (`run/guerradr_sticktime/frame`, or `--frame PATH`).
- Display timing (3D stereo only, off by default): with `stereo=sbs`, after setup succeeds the
  UI uses the experimental DJI display HAL path (`duss_hal_display_timing_set`, outside the
  documented `tg_ui` API) to switch VOP0 to 3D timing 1901 and drives VOP1 for the right eye.
  Every normal exit (`tg_ui_close`, SIGTERM/SIGINT) or setup error restores native 2D timing
  2011 (fallback `{0,0,0}`). Only when `stereo=sbs` is configured, a detached timing guard
  (fork + setsid, child clears `LD_PRELOAD` and inherited fds) holds an `O_CLOEXEC` pipe; if
  `sticktime_ui` dies without restoring (SIGKILL, crash, tgd stop), the pipe closes and the
  guard restores 2D timing and exits. Mono starts no guard process, and `tg_ui_reset_stale_3d()`
  at startup only forks if `/proc/display/timing` still shows VOP0 on 1901. Hardware validation
  of this display path on the Goggles 3 (firmware 01.00.1600, 0.2.1/0.2.2 builds): timing 1901
  during stereo, `kill -9` restored 2011 and left no guard/sim process, clean exit restored
  2011 and left no processes; recorded in `STATUS.md`. The 0.2.3 manifest/guard changes pass
  host tests and the device build (`tg dev pack`); an on-goggles retest is still pending.
- The UI presents in two modes: with the RC link up it converts the RGB565 frame straight to
  NV12 in the video-plane slot (`tg_ui_present_rgb565`, ~7 ms, 58-60 fps; in stereo each eye is
  converted into its own 1280x720 VOP slot, timing 1901); for the FAILSAFE / WAITING FOR RC
  STREAM overlay states it blits the frame onto the 1920x1080 `tg_ui` canvas, draws the banner
  and uses `tg_ui_present` (~23 fps; in stereo the canvas is built from the left eye only and
  sent identically to both eyes, so the banner states never squeeze both eyes into one view).
- UI -> sim: `run/guerradr_sticktime/keys.sock` (mode `0600`, only the same-uid UI) - one byte
  per key (`U D L R O B X`), mapped to `HOST_KEY_UP/DOWN`, `ETX_EVT_PREV/NEXT/ENTER/EXIT/EXIT_LONG`.
- Sim <- ELRS Joy: `$TG_RUN_ROOT/guerradr_elrs_joy/stream.sock` — the frozen 84-byte ELRJ
  record v1. The sim validates magic/version (a mismatch is reported as an ABI error in the
  log), reconnects every 300 ms, and never opens UDP or HTTP itself.

The ELRS channel mapping is: CH1 roll, CH2 pitch, CH3 throttle (0..1 -> -1024..+1024), CH4 yaw,
CH5..CH16 switches scaled to -1024..+1024; the StickTime Pi mixer (`settings` `channel_order`,
default AETR, invert, pause channel) feeds the EdgeTX Lua API.

Nothing runs inside `dji_glasses`, there is no preload, and no `/system` or `/vendor` file is
written. Files the mod creates live in its run directory only (`run/guerradr_sticktime/`:
extracted game files and fonts, `sticktime.txt`, `keys.sock`, saves/tracks); the per-frame
buffer on the device is RAM-backed shared memory, not a file on flash.

## Build and test

Host (PC, MSYS2 or Linux): the UI toolkit sources are vendored in `vendor/tgkit/`; the SDK
headers come from a Tinkerglass checkout (`TG_CHECKOUT` or `vendor/tinkerglass` next to this
repo):

```sh
sh test/build_host.sh          # builds sim + ui + test tools into build/sticktime-host
sh test/sim_host_test.sh       # all host tests (rebuilds first; SKIP_BUILD=1 to reuse)
```

The host tests cover: `input_tg` against a scripted ELRS stream (center -> moved -> failsafe
record -> recovery -> EOF); the sim's `tg` frame file, key socket, frame-header flags and the
inherited shared-memory frame-fd transport (the sim maps the RAM buffer and creates no frame
file); the
`dji_rc` stub staying neutral (NO_RC) without opening the stream; the `sticktime_ui` host build
(spawns the sim, presents frames, forwards keys, cleans up); the RGB565 -> NV12 converters
(`nv12_test.c`: mono 1920x1080 and stereo eye 1280x720); headless
layout scenarios at 640x360, 960x540 and 1280x720; the stereo game patch (SBS frame, eye
parallax, HUD zero disparity, eye containment); and the UI config plumbing (render_res, live
mono -> stereo -> mono sim restart, stereo NV12 dumps with differing eyes, overlay banners
identical in both eyes, the real FPS overlay drawn in both eyes when the game's Show FPS is
on, and input_source pass-through); `tools/embed_assets.py --check` (the generated
`src/assets_embed.c` matches `assets/sd` and the fonts); and `mcu_temp_test` (the DUSS7F
`real_soc`/`temperature` parser and 256 KiB tail read).

- `sticktime_sim` is linked with `-ffunction-sections -fdata-sections -Wl,--gc-sections`
  (`mod.json`): unreferenced vendored helpers (the `plat_spawn`/`plat_run_capture` shell
  helpers, the gpu helper/fork/exec helper and the console/vcio paths in `sys.c`) are not in
  the binary (no `/bin/sh`, `/dev/tty`, `/dev/vcio` or GPU helper strings). `sticktime_ui`
  vendors the pinned toolkit; only `ui.c` and `ui_internal.h` differ from upstream, and
  `vendor/tgkit/local-changes.patch` is the complete diff against commit `63d0d18`.
- `src/assets_embed.c` is generated from `assets/sd/` and the Roboto fonts by
  `tools/embed_assets.py`; `python tools/embed_assets.py --check` verifies it byte-for-byte.
- Host tests cover the frame-fd transport, the converters, stereo/layout/config scenarios and
  the real FPS overlay; `tg dev check` stays clean.

Device build (Android NDK r27c): put this checkout at `mods-external/<id>` of a Tinkerglass
checkout, then:

```sh
ANDROID_NDK_HOME=... node bin/tg.js dev build --only=guerradr_sticktime --platform=zv902
node bin/tg.js dev check --dir=../../<checkout> --target=g3
node bin/tg.js dev pack --dir=../../<checkout>      # out/tinkerglass-mod.zip
```

Sizes: `sticktime_sim` ~788 KB, `sticktime_ui` ~63 KB.

## Performance on the goggles

The simulator (`sticktime_sim`) runs the game at up to 60 Hz (the real FPS counter in the
default `render_res=auto` mono 960x540 configuration reads 58-59). The UI presents 58-60
frames/s on the device in mono and stereo at 640x360:

- With the RC link up, `sticktime_ui` converts the 640x360 RGB565 frame straight into the NV12
  video-plane slot(s) (`tg_ui_present_rgb565`, vendored toolkit extension): ~7 ms per frame in
  mono, 8.7-9.5 ms in stereo (two eyes), no BGRA canvas, 58-60 fps.
- With FAILSAFE / WAITING FOR RC STREAM showing, it draws the frame and banner on the
  1920x1080 `tg_ui` canvas and uses `tg_ui_present`: ~23 fps, the toolkit's scalar 1080p
  conversion costs ~29-34 ms (those states are informational; the sim itself keeps 60 Hz).
- `tg dev snap` works in both modes: the UI refreshes the canvas from the current frame when a
  screenshot is requested.

Resolution (measured on the Goggles 3, firmware 01.00.1600):
- `render_res=640x360`: the direct LUT presenter uses its 3x3 fast path (mono) /
  2x2 per eye (stereo, 1280x720 NV12 per VOP). Mono: 58-60 fps presented, `present` ~7 ms.
  Stereo: 57-60 fps presented, `present` 8.7-9.5 ms.
- `render_res=960x540`: exact 2x2 to 1920x1080 in mono -> **57-59 fps presented, `present`
  9.4-9.8 ms** (a viable sharper mono mode). In stereo the eye scaling is 4:3
  (960x540 -> 1280x720, generic map path) and the sim draws twice: **33 fps, `present`
  27 ms** - not usable at 60 fps.
- `render_res=1280x720`: 1.5x in mono (generic map path), 1:1 per eye in stereo. Mono: 31-35 fps,
  `present` 26-30 ms. Stereo: **31-40 fps, `present` 22-23 ms** steady (the 1:1 eye path is
  cheaper than 960x540's 4:3 path; the sim draws 2560x720); the user found the ~40 fps "fluent
  enough with 40 FPS with steady gameplay".
- `render_res=1920x1080`: native 1:1 mono only: **~33 fps, `present` 24 ms** (sim 33 Hz);
  very heavy in stereo (the sim would draw 3840x1080) - stress only. Mono 1920x1080 CPU: ui
  ~72% of one core, sim ~100% of one core, system 82.2% of 4 cores busy, RSS 21/15 MB.
- Stereo 1280x720 CPU: ui ~80% of one core, sim ~83% of one core, system 75.8% of 4 cores
  busy, RSS 19/12 MB. The goggles expose no thermal zones.
- Recommendation (adopted as defaults, `render_res=auto`): **mono 960x540** (~57-59 fps at
  exact 2x2, sharper than 640x360) and **stereo 1280x720** (~31-40 fps at 1:1 per eye, the
  sharpest stereo picture; the user chose it as the stereo standard). Explicit `640x360` is
  the choice for a locked ~60 fps (mono 58-60, stereo 57-60); `1920x1080` mono and stereo
  960x540/1920x1080 are stress settings only. The real FPS counter (Show FPS) shows the
  presented rate.
- **Anti-aliasing is not shipped.** A presenter `aa_mode` (`soften`: neighbour-blended luma
  and 2x2 averaged chroma in the RGB565 -> NV12 converter; `ysmooth`: one luma edge-smooth
  pass over the converted Y plane) was implemented and measured on the goggles in stereo
  640x360: `soften` dropped the UI to 38-39 fps (`present` 23-24 ms), `ysmooth` to 7.4 fps
  (`present` 132 ms), and the visual difference in flight was too subtle to notice. The code
  and config option were removed; see `DECISIONS.md` and `STATUS.md`.

Stereo (`stereo=sbs`, default per-eye 640x360): the game renders a 1280x360 SBS frame (both
eyes' draw calls; physics, input and menus are shared), the UI converts each eye to a 1280x720
NV12 slot and pushes VOP0 (left) and VOP1 (right) at display timing 1901. On the goggles
stereo 640x360 holds 57-60 fps presented (`present` 8.7-9.5 ms) at `eye_sep=4` (0.08 m virtual
baseline; human average IPD is ~63 mm = `eye_sep=3` with the 2 cm step - 3 is the statistical
mean, 4 a mild hyperstereo the user preferred). All `eye_sep` values 2..10 measured the same
frame rate. On any stereo setup failure the app logs a warning and restarts the sim in mono;
VOP0's 2D timing is restored on exit/signals, by the stereo-only timing guard if the UI dies,
and by the stale-3D startup check.

The UI spawns the sim at the configured `render_res` (`auto` default: 960x540 mono /
1280x720 stereo); `sticktime_sim --size WxH [--ipd M] [--input SRC]` overrides it. The
UI logs `config: stereo=... eye_sep=... render_res=... input=...` at start and on changes, and
`ui: N frames (X fps), sim .. Hz; blit .. ms, present .. ms; tmp NN.N C` every 2 s to the
Tinkerglass log. The `tmp` field is the **battery pack MCU temperature** read from the newest
DUSS7F `real_soc:...temperature:<tenths C>` line in `/blackbox/system/system.log` (last
256 KiB, polled every 5 s, read-only; same source and parsing rules as
[flightdeck](https://github.com/kalabayevaltair/tinkerglass-mod-flightdeck)) and is `n/a` when
the log or value is unavailable; nothing is drawn on screen for it and nothing is sent
anywhere. This read is disclosed in `mod.json` (description, summary and capabilities).
Device measurements are recorded in `STATUS.md`.

## Credits

- **[juricabi](https://github.com/juricabi)** — creator and designer of StickTime. All credit
  for StickTime itself — the original [StickTime](https://github.com/juricabi/sticktime) Lua
  game and the [StickTime Pi](https://github.com/juricabi/sticktime-pi) C host with its EdgeTX
  Lua API, RGB565 renderer and software 3D engine — goes to him. This repository only ports
  and packages his work for the DJI Goggles 3 on Tinkerglass.
- **Tinkerglass** ([tinkerglass-org/tinkerglass](https://github.com/tinkerglass-org/tinkerglass))
  — mod platform, SDK, UI toolkit, mod builder and release infrastructure.
- **kalabayevaltair** — flightdeck ([tinkerglass-mod-flightdeck](https://github.com/kalabayevaltair/tinkerglass-mod-flightdeck)),
  whose `/blackbox/system/system.log` (DUSS7F) temperature parsing rules StickTime mirrors
  for the MCU temperature in its stats log.
- **adigu** — Goggles 3 port and mod packaging, ELRS Joy integration, direct RGB565 -> NV12
  presenter, stereo 3D patch/two-plane presenter, config and resolution ladder, FPS counter.
- **Lua 5.3**, **stb_truetype**, **stb_image_write**, **Roboto** (SIL OFL) and the other
  upstream projects whose licenses are listed in `THIRD-PARTY-NOTICES` and `vendor/`.

## Provenance, licenses, trust

- `sticktime_sim` and the vendored StickTime Pi / StickTime game are **GPL-2.0-only**;
  `sticktime_ui` and the vendored toolkit copy in `vendor/tgkit/` are **AGPL-3.0-or-later**;
  `src/frame_abi.h` is CC0. See `LICENSE`, `NOTICE`, `THIRD-PARTY-NOTICES`,
  `vendor/PROVENANCE.md`, `vendor/tgkit/PROVENANCE.md` and the copied upstream `LICENSE` files.
- Releases are built and signed by GitHub Actions (`.github/workflows/ci.yml`); each release
  announces itself to `https://api.tinkerglass.org`. The Tinkerglass marketplace lists trusted
  mods by default: mods built in the `tinkerglass-org` organization, or releases attested by a
  Tinkerglass maintainer after a review in
  [tinkerglass-org/tinkerglass-mods](https://github.com/tinkerglass-org/tinkerglass-mods).
  Until a release is attested, the web app lists it only with Developer mode ("Show and
  install untrusted mods") and the CLI needs `--allow-untrusted`.
