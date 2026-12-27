# StickTime on DJI Goggles 3 — Setup Guide

**Fly the StickTime FPV simulator inside your DJI Goggles 3 with the ELRS radio you already own — no PC, no link cable, no extra receiver in the field.**

<p align="center">
  <a href="images/sticktime-release-clip.mp4"><img src="images/sticktime-release-clip-poster.jpg" alt="Watch the 20-second StickTime on Goggles 3 release clip" width="280"></a><br>
  <em><a href="images/sticktime-release-clip.mp4">▶ Watch the 20-second release clip (vertical 1080×1920, with sound)</a></em>
</p>

> ### ⚠️ Safety first — props off
>
> **Remove your props or unplug the quad's battery before you fly the simulator.** Your radio still
> moves the sticks and can transmit while StickTime is running. Never leave a live quad powered on
> the bench while you are flying the sim.

---

## What you are building

```
RC radio + ELRS TX module  ──2.4 GHz Wi-Fi hotspot──▶  DJI Goggles 3
                                 (Network → ELRS Joy → StickTime)
```

![Connection map: radio + ELRS TX module join the goggles 2.4 GHz hotspot, then Network, ELRS Joy and StickTime pass the sticks to the simulator](images/sticktime-connection-map.png)

Your radio talks to its ExpressLRS TX module as usual. The module puts your stick positions on a
tiny 2.4 GHz Wi-Fi network hosted by the goggles. On the goggles:

- **Network** runs the 2.4 GHz hotspot,
- **ELRS Joy** discovers the module and turns its Wi-Fi joystick stream into a live RC stream,
- **StickTime** reads that stream and runs the full-screen FPV simulator.

Everything works anywhere — no router or internet connection is needed.

---

## What you need

| Item | Details |
|---|---|
| **Goggles** | DJI Goggles 3, firmware **01.00.1600** (or newer 1.x). Update with DJI Fly first if needed. |
| **Radio + TX module** | An ExpressLRS TX module with Wi-Fi (**ESP32**-based 2.4 GHz modules; ExpressLRS **3.4 or newer**). Standard **AETR** channel order on your model (CH1 Roll, CH2 Pitch, CH3 Throttle, CH4 Yaw). |
| **Computer** | Windows, macOS or Linux with **Chrome or Edge** (desktop recommended; Chrome on Android also works, iPhone/iPad cannot connect). |
| **USB-C data cable** | A data cable, not a charge-only cable. Only needed for the one-time Tinkerglass install. |
| **Tinkerglass** | **0.5.0 or newer** with the marketplace. See the dev-preview note below. |

> ### 🧪 Dev preview note (December 2026)
>
> StickTime **0.2.2** and ELRS Joy **0.1.2** are attested and trusted, but the public
> `https://tinkerglass.org/app/` site is still **0.4.0** and does not show the marketplace yet.
> Until 0.5.0 is live on tinkerglass.org, start the 0.5.0 dev web app:
>
> 1. Install [Node.js](https://nodejs.org) **24 or newer**.
> 2. Open a terminal (PowerShell on Windows) and run:
>
>    ```sh
>    npm install -g tinkerglass@latest
>    tg web
>    ```
>
>    On Windows you can use `tg.cmd web` if PowerShell blocks scripts.
> 3. Open **http://localhost:5199/app/** in Chrome or Edge and leave the terminal window open.
>
> Once the marketplace is live on tinkerglass.org, just use that site — the steps are identical.
>
> **Windows USB driver:** the first time, install the **WinUSB** driver for the goggles'
> **BULK Interface (Interface 4)** with [Zadig](https://zadig.akeo.ie/) — see the
> [Tinkerglass README](https://github.com/tinkerglass-org/tinkerglass#readme) for the short
> walkthrough.

---

## Setup in 5 steps

![Setup flow: 1 Install, 2 Hotspot, 3 Module, 4 ELRS Joy, 5 StickTime](images/sticktime-setup-flow.png)

### Step 1 — Install Tinkerglass + the three mods

1. Open the Tinkerglass web app (dev note above) and plug the goggles into your computer with the
   USB-C data cable.
2. Click **Connect** and pick the goggles when the browser asks. If prompted, let Tinkerglass enable
   ADB.
3. Open the mod installer and find the **Available mods** list. Tick:
   - **Network** — official Tinkerglass mod; runs the Wi-Fi hotspot/join link on the goggles.
   - **ELRS Joy** — reads the ELRS TX module's Wi-Fi joystick stream.
   - **StickTime** — the FPV simulator. It needs ELRS Joy, so keep both ticked.
4. Click **Preview**, check the plan, then **Install** (or **Try until restart** for a temporary
   RAM-only test). Wait for the health check to finish, then unplug USB.

All three appear as trusted mods — no Developer mode or "untrusted" setting is needed.

> The goggles' own menu for everything below is **More → tinkerglass → Mods**. Shortcut:
> push the joystick **left** on the home screen to open the tinkerglass console.

### Step 2 — Make the goggles a 2.4 GHz hotspot

Most ELRS TX modules only have **2.4 GHz Wi-Fi**, so the goggles' default 5 GHz hotspot must be
switched off.

1. Stay in the Tinkerglass web app, connected to the goggles, and open **Mods → Network**
   (the settings can also be edited on the goggles' Network page — only the name and password
   must be entered in the app, because the goggles have no keyboard).
2. Set:
   - **Mode:** `Hotspot`
   - **5 GHz hotspot:** **OFF**
   - **Channel:** `6` (or `1` / `11`)
   - **Hotspot name / SSID:** for example `Goggles3-ELRS`
   - **Hotspot password:** your own password, at least 8 characters
     (the default `tinkerglass` password is public — change it)
3. Save the settings.
4. On the goggles, open **More → tinkerglass → Mods → Network** and switch **Network ON**.
   Wait until the page shows the link is **up** with address **192.168.4.1**. The page also shows
   the hotspot name and password, so you can read them on the goggles while typing them into the
   radio/phone.

> **Someone already on a home network?** If you prefer your home 2.4 GHz Wi-Fi, set Mode to `Join`,
> pick a 2.4 GHz network, and connect the TX module to the same one. For flying at the field,
> **Hotspot** is the recommended setup — it needs no router.

### Step 3 — Put the ELRS TX module on the goggles hotspot

1. Power your radio with the ELRS TX module and select a model (a duplicate sim model is a good
   idea so simulator time can never change your real quad's model settings).
2. On the radio open the **ExpressLRS** Lua script → **WiFi Connectivity** → **Enable WiFi**
   (the first entry — not Enable RX WiFi / Backpack WiFi). The radio shows **WiFi Running…**.
   The module's Wi-Fi is now on.
3. On your phone or laptop, join the Wi-Fi network **`ExpressLRS TX`** (password:
   **`expresslrs`**). If the device warns there is no internet, choose **Stay connected / Use
   without internet**.
4. Open a browser and go to **http://10.0.0.1** (if that does not load, try
   **http://elrs_tx.local**).
5. In the ExpressLRS web UI open the **WiFi** tab and enter the **goggles hotspot name and
   password** from Step 2. Save the settings. The module stores them and will join that hotspot
   whenever Wi-Fi is enabled. If saving exits Wi-Fi mode, go back to **WiFi Connectivity → Enable
   WiFi** on the radio (wait for **WiFi Running…** again).

Back on the goggles, open **Network** again: the module should appear as a connected client with
an IP address in **192.168.4.50 – 192.168.4.150** (for example `192.168.4.105`). Keep the radio on
and showing **WiFi Running…**.

> **`ExpressLRS TX` does not show up?** The module already remembers a Wi-Fi network. Either join
> that known network with your phone/laptop and open **http://elrs_tx.local** to enter the goggles
> hotspot details, or skip Hotspot mode and let both the module and the goggles join the same
> 2.4 GHz home network (Step 2 note).

### Step 4 — Switch ELRS Joy ON and wait for green ACTIVE 250 Hz

1. On the goggles open **More → tinkerglass → Mods → ELRS Joy**.
2. Leave the defaults: **`target_ip`** empty (automatic discovery), **`rate_hz = 250`**,
   **`channels = 16`**.
3. Switch **ELRS Joy ON**.
4. Watch the status. On the goggles' Home screen the **ELRS Joy** card goes from grey
   **SEARCHING** to green **ACTIVE 250 Hz** (with P99 latency and packet loss in the detail line).
5. Optional stick check: open **Mods → ELRS Sticks** and move your sticks — the Roll, Pitch,
   Throttle and Yaw bars should follow. Press **BACK** to close the viewer; ELRS Joy keeps running.

> **Still SEARCHING after ~15 seconds?** The module IP is shown on the Network page — set
> **`target_ip`** to that IP in the ELRS Joy settings (in the app or on the goggles), then switch
> **ELRS Joy OFF → ON**. More fixes are in the troubleshooting diagram below.

### Step 5 — Open StickTime and fly

1. Make sure **ELRS Sticks is closed** — ELRS Joy serves **one stream client at a time**
   (closing the viewer with BACK is enough; ELRS Joy stays on).
2. On the goggles open **More → tinkerglass → Mods → StickTime** and choose **Open**. The
   StickTime menu appears after a second or two.
3. Fly!
   - **Radio sticks** fly the quad: **CH1 Roll, CH2 Pitch, CH3 Throttle, CH4 Yaw** (default AETR);
     **CH9–CH16** are switches.
   - **Goggle joystick**: up/down/left/right and press (OK) navigate the StickTime menus;
     **BACK** goes back.
   - **Long BACK** exits StickTime and returns to the stock goggles UI.

That is it — you are flying StickTime completely inside the goggles.

---

## What to expect

| Thing | Default behaviour |
|---|---|
| **Picture** | 2D mono, `render_res=auto` = **960×540**, about **58–59 fps** presented |
| **3D (optional)** | `stereo=sbs` renders both eyes at **1280×720 per eye**, about **31–40 fps** |
| **FPS counter** | Turn on **Show FPS** in the game's settings for a real presented-FPS counter at the bottom of the screen |
| **FAILSAFE** | If the stick stream stops for more than 0.15 s, throttle is cut, sticks centre and a red **FAILSAFE** banner appears. It recovers automatically when the stream returns — move the throttle deliberately |
| **Waiting overlay** | **WAITING FOR RC STREAM** means ELRS Joy is off, or ELRS Sticks is still open. Close ELRS Sticks and/or switch ELRS Joy ON; StickTime recovers by itself in ~1–2 s |

### Optional settings

Open the StickTime settings in the Tinkerglass web app (or on the goggles' StickTime page).
Changes are **live**: the simulator restarts by itself in about a second.

| Setting | Default | What it does |
|---|---|---|
| `stereo` | `off` | `off` = normal 2D. `sbs` = stereoscopic 3D (side-by-side, 1280×720 per eye, ~31–40 fps) |
| `eye_sep` | `4` | 3D depth strength: 1–10; 3 is about average human IPD, 4 is a mild hyperstereo (default); higher = stronger depth |
| `render_res` | `auto` | `auto` = 960×540 in 2D / 1280×720 per eye in 3D. `640x360` is the choice for locked ~60 fps (mono and stereo). `1920x1080` is very heavy — stress test only |
| `input_source` | `auto` | Keep `auto` (or `elrs_wifi`) to read the ELRS Joy stream. `dji_rc` is a placeholder and not ready |

**3D stereo and the display:** 3D is **off by default**. Turning it on (`stereo=sbs`) uses the
goggles' experimental display HAL path (outside the documented UI toolkit API) to switch the
screens to 3D timing 1901. StickTime restores normal 2D timing 2011 on exit; while 3D is on, a
small stereo-only guard process restores it if StickTime crashes or is killed. Mono mode starts
no guard process. This path was tested on the Goggles 3 with firmware 01.00.1600.

**Battery temperature log read:** while running, StickTime reads the last 256 KiB of
`/blackbox/system/system.log` every 5 s (read-only) to add the battery pack MCU temperature to
its own log line (`tmp 26.0 C`). The value is not shown on screen and is not sent anywhere.

**Channel order:** StickTime expects **AETR** by default. If your radio uses a different order
(TAER, etc.), either reorder the channels on your radio's model page or change `channel_order` in
`run/guerradr_sticktime/sticktime.txt` (a permutation of the letters `A E T R`).

---

## Troubleshooting

![Troubleshooting flow: grey SEARCHING, green ACTIVE and red FAILSAFE, with the fixes for each](images/sticktime-troubleshooting-flow.png)

| What you see | What it means | Fix |
|---|---|---|
| **SEARCHING** (grey on Home) | ELRS Joy has not heard the TX module yet | Check Network is **ON**, hotspot is **2.4 GHz** (5 GHz OFF), module is in **WiFi Running…**, module has an IP on the Network page. Re-enter the goggles SSID/password in the module's **WiFi** tab at `http://10.0.0.1`; power-cycle the module; then toggle **ELRS Joy OFF → ON**. If the module has an IP, set **`target_ip`** to it first. |
| **FAILSAFE** (red on Home) | No stick frames for more than 0.15 s | Keep the radio close to the goggles, check the module still shows **WiFi Running…**. Toggle **ELRS Joy OFF → ON**; power-cycle the TX module and enable WiFi again. |
| StickTime shows **WAITING FOR RC STREAM** | ELRS Joy is off, or **ELRS Sticks is still open** | Close **ELRS Sticks** (BACK), make sure **ELRS Joy** is ON and green **ACTIVE**. StickTime recovers in ~1–2 s. |
| StickTime shows red **FAILSAFE** | Wi-Fi stick stream dropped briefly | Throttle is cut and sticks are centred. Restore the link; once **ACTIVE** returns, move the throttle deliberately. |
| **`ExpressLRS TX`** Wi-Fi is missing | Module already has a saved Wi-Fi network | Connect to that network and open `http://elrs_tx.local` to change its Wi-Fi settings, or use Network **Join** mode on the same 2.4 GHz network. |
| Module never appears on the goggles Network page | Module not joining the hotspot | Confirm hotspot password exactly (case-sensitive), 5 GHz hotspot is OFF, and the module's WiFi tab has the same SSID/password. Re-enable WiFi on the radio or power-cycle the module. |
| Module stopped responding after an app crash | Module still streams to the dead client and does not broadcast its beacon | Power-cycle the TX module, then enable WiFi again. |
| Sticks move the wrong way or do nothing | Channel order or invert mismatch | Default is **AETR** on CH1–CH4. Fix the model channel order or edit `run/guerradr_sticktime/sticktime.txt` (`channel_order`, e.g. `TAER`). |

**Clean shutdown:** exit StickTime with **long BACK**, then switch **ELRS Joy OFF** before switching
**Network OFF**. Switching ELRS Joy off sends the module a `joystick_end` so it stops streaming and
can be found again next time.

---

## Optional: command-line helpers (for developers)

While the 0.5.0 dev app is used, these commands from the Tinkerglass CLI (`npm i -g tinkerglass`)
are handy. Run them with the goggles connected via ADB (`tg adb` or the app's Connect button):

```sh
tg network                                   # show hotspot/join settings and state
tg config guerradr_elrs_joy target_ip=192.168.4.105   # optional: skip discovery
tg config guerradr_sticktime stereo=sbs      # optional: turn on 3D
tg logs --mod=guerradr_elrs_joy              # ELRS Joy log
tg logs --mod=guerradr_sticktime             # StickTime log (also shows tmp NN.N C battery MCU temp)
```

---

## How it works (short version)

1. The goggles' **Network** mod hosts a 2.4 GHz hotspot at `192.168.4.1`.
2. The ELRS TX module joins that hotspot and sends a discovery beacon on UDP 11000.
3. **ELRS Joy** answers with `POST /udpcontrol action=joystick_begin` (250 Hz, 16 channels); the
   module streams its sticks back over UDP, and ELRS Joy publishes them on a local stream socket.
   It drops to FAILSAFE when no frame arrives for 150 ms.
4. **StickTime** reads only that socket (it never opens UDP or HTTP itself) and renders the game
   full screen. Nothing runs inside `dji_glasses`, there is no preload, and no `/system` or
   `/vendor` file is modified.

---

## Credits & links

- **StickTime** — original game and StickTime Pi host by
  [juricabi](https://github.com/juricabi); Goggles 3 port and Tinkerglass packaging in
  [guerradr/tinkerglass-mod-sticktime](https://github.com/guerradr/tinkerglass-mod-sticktime).
- **ELRS Joy** — [guerradr/tinkerglass-mod-elrs_joy](https://github.com/guerradr/tinkerglass-mod-elrs_joy).
- **Tinkerglass** — [tinkerglass-org/tinkerglass](https://github.com/tinkerglass-org/tinkerglass) ·
  [tinkerglass.org](https://tinkerglass.org).
- **ExpressLRS** — [expresslrs.org](https://www.expresslrs.org).
- Mod review / feedback — [tinkerglass-org/tinkerglass-mods](https://github.com/tinkerglass-org/tinkerglass-mods).

*Safety reminder: remove props or unplug the quad battery before flying the simulator.*
