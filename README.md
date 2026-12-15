# ios-ble-hid-multitouch

[English](README.md) | [简体中文](README.zh-CN.md)

> **Part of `iHIDCore`** — *Open-source HID capabilities for Apple devices.*

**Native 1:1 absolute positioning and up to 5-finger multi-touch gestures (`pinch`, `rotate`, 2-finger 3D tilt, 5-finger spread/swirl) on unjailbroken iOS & iPadOS over standard BLE HID (`Usage Page 0x0D`) using an ESP32-S3 — zero AssistiveTouch cursor, zero calibration, 4-orientation landscape support (≤ 0.2 pt error), and native Home Screen navigation (~100 ms).**

> Real-device verified on unjailbroken **iPhone 17 Pro (iOS 27)** and **iPad mini (A17 Pro)** with **Settings › Accessibility › Zoom = ON (1×)** (`NimBLE-Arduino 2.5.1`, `esp32:esp32 3.3.12`).

---

## Demo

Single unedited one-take demo on an unjailbroken **iPhone 17 Pro (iOS 27)** over BLE HID (**Zoom = ON at 1×**, no AssistiveTouch, no calibration):
1. **Safari touch probe (5 simultaneous contacts)**: 2-finger pinch → 2-finger 90° rotate → 5-finger starburst spread → 5-finger swirl (`Peak simultaneous: 5`, `pointerType="touch"`).
2. **Automatic app switch**: bottom home-bar swipe right straight into Apple Maps.
3. **Apple Maps multi-touch**: pinch zoom-in → rotate +120° → 2-finger 3D tilt → rotate back to North → 2-finger 2D flatten → pinch zoom-out.

https://github.com/user-attachments/assets/e034ce63-8705-4356-81f0-5c525b7399fe

---

## Why This Matters

Conventional unjailbroken iOS hardware automation relies on a Bluetooth/USB mouse with **AssistiveTouch**, which has severe limitations:

| Approach | Positioning | Multi-Touch | Key Limitations |
| :--- | :--- | :--- | :--- |
| **Relative HID Mouse** | Requires homing & screen calibration | Single pointer only | Drift, slow sweeps, cannot pinch/rotate/tilt, visible AssistiveTouch cursor |
| **Absolute HID Mouse (BLE)** | 1:1 with AssistiveTouch | Single pointer only | Prone to gesture lag / stuck input over BLE; still single-finger only |
| **This Project: HID Touch Digitizer (`0x0D`)** | **1:1 native screen coordinates (0..10000), zero calibration** | **Up to 5 simultaneous `UITouch` contacts** | **No AssistiveTouch cursor, zero stuck input, native pinch / rotate / 3D tilt / 5-finger gestures** |

When **Settings › Accessibility › Zoom** is enabled (kept at **1×** — no magnification needed), iOS delivers standard HID Touch Screen Digitizer (`Usage Page 0x0D`, `Usage 0x04`) reports as genuine multi-touch `UITouch` / `PointerEvent(pointerType: "touch")` events rather than mouse pointer events.

---

## How It Works (Why Zoom = 1×?)

A common misconception is that this project uses the Zoom lens/magnifier UI to move or click. **It does not.**

- **Zoom (1×) is only a system gate**: Normally, iOS ignores incoming HID Touch Screen Digitizer (`Usage Page 0x0D, Usage 0x04`) reports from external BLE/USB peripherals. When **Accessibility › Zoom** is switched ON (even at **1×**, with zero visual magnification), iOS activates its accessibility digitizer routing path and translates incoming HID Touch Screen reports directly into native `UITouch` events delivered to the foreground app.
- **No pointer movement is needed — every frame carries absolute finger contacts**: Each 31-byte BLE HID notification describes up to 5 simultaneous fingers: `5 × [TipSwitch (1b), ContactID (8b), X (0..10000), Y (0..10000)] + ContactCount (8b)`.
  - **Tap & focus a text field**: Send `Tip=1` at the text field's `(x, y)` → hold ~45 ms → send `Tip=0` at the same `(x, y)` → send `ContactCount=0`. To iOS, this is indistinguishable from a physical finger tap, so the text field focuses immediately.
  - **Swipe / drag**: Keep `Tip=1` while streaming interpolated `(x, y)` frames every ~12 ms, then clean-lift with `Tip=0` at the final point.
  - **Multi-touch (`pinch`, `rotate`, 5-finger)**: Populate 2–5 contact slots (`ContactID 0..4`) in the same 31-byte frame.
- **Typing into the focused field**: This repo handles **touch & focus (`0x0D`)**; to inject arbitrary text/Chinese/Emoji once focused, pair it with sibling repo **[`ios-ble-hid-unicode`](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** (`Usage Page 0x10`) or a standard HID keyboard (`0x07`).

```mermaid
flowchart LR
    A["ESP32-S3<br/>BLE HID Digitizer (0x0D)<br/>31-byte 5-Finger Report"] -->|"Tip=1 / (x,y) / ContactID"| B["iOS HID Event Pipeline<br/>(Unlocked by Zoom = ON at 1×)"]
    B -->|"Native UITouch<br/>(no cursor, no zoom-in)"| C["Foreground iOS App<br/>(Tap / Swipe / Pinch / Focus Input)"]
    D["Optional: HID Unicode (0x10)<br/>ios-ble-hid-unicode"] -.->|"Direct UTF-16LE Text"| C
```

---

## Real-Device Verification

### 1. iPhone 17 Pro (iOS 27, BLE HID, Zoom = ON 1×)

| Test | Distinct `pointerId`s | Max Simultaneous | Observed Result |
| :--- | :---: | :---: | :--- |
| Single tap (`5000, 5000`) | 1 | 1 (`touch`) | `nx=5000` (0 px horizontal error), 82 ms |
| Single swipe (`5000,6800 → 5000,3200`) | 1 | 1 (`touch`) | 20 smooth `touchmove` frames, clean lift |
| 2-finger pinch-out (`r: 900 → 3000`) | **2** | **2** (`touch`) | 25–26 symmetric frames/finger, clean lift |
| 2-finger 90° rotation | **2** | **2** (`touch`) | 26–27 arc frames/finger, clean lift |
| 3 / 4 / 5-finger simultaneous tap | **3–5** | **3–5** (`touch`) | All contacts land and lift cleanly |
| 5-finger starburst spread | **5** | **5** (`touch`) | **26/26 frames delivered on all 5 fingers, 0 dropped** |
| Apple Maps live test (`162` reports) | **2** | **2** (`touch`) | Pinch zoom, ±120° rotate, 3D tilt/flatten (`fail=0`) |
| Native Home Screen (`Consumer 0x0040`) | — | — | Returns to Home Screen in ~100 ms |

### 2. Landscape iPad Verification — iPad mini (A17 Pro)

Tested in both landscape orientations (`1133×744` logical, `744×1133` physical):
- **Fixed physical portrait axes**: iPadOS does not auto-rotate HID Touch Screen axes. Applying the exact inverse transforms below landed within **≤ 0.2 pt** across all 4 screen targets in both landscape orientations:
  - `orient 0` (`.portrait`): `(hx, hy) = (x, y)`
  - `orient 1` (`.landscapeRight`, charging port on right): `(hx, hy) = (10000 - y, x)`
  - `orient 2` (`.landscapeLeft`, charging port on left): `(hx, hy) = (y, 10000 - x)`
  - `orient 3` (`.portraitUpsideDown`): `(hx, hy) = (10000 - x, 10000 - y)`
- **iPadOS gesture boundary**: 1-finger and 2-finger gestures (`tap`, `swipe`, `pinch`, `rotate`) and Consumer Home (`0x0040`) work identically to iPhone. On iPadOS, simultaneous 3+ finger touches are intercepted by iPadOS Zoom / 4–5 finger Multitasking gestures (unlike iPhone, where all 5 contacts reach apps).

---

## 5 Hardware Engineering Takeaways

1. **Clean lift semantics prevent top-left corner jumps**: Always send a release frame with `Tip Switch = 0` at each active finger's **last `(x, y)`** coordinate, wait ~12 ms, and *then* send an empty `Contact Count = 0` frame. Sending `(0, 0)` directly on lift makes iOS drag the release toward the top-left corner.
2. **Portrait physical axis mapping on iPadOS/landscape apps**: Always transform logical screen coordinates into the physical portrait panel frame (`orient 0..3`).
3. **GATT Report Map caching on iOS**: iOS caches a bonded device's BLE HID Report Map. When changing descriptors during development, either emit a GATT Service Changed indication or **Forget Device + re-pair** in Settings › Bluetooth.
4. **Native Home Screen without bottom-bar swipes**: Pairing Consumer Control `Menu (0x0040)` as Report ID 2 returns both iOS and iPadOS to the Home Screen in ~100 ms regardless of orientation.
5. **Combinable with `ios-ble-hid-unicode`**: The 5-contact Digitizer + standard Mouse/Keyboard/Consumer + 25-byte Unicode (`0x10`) report map totals **493 B ≤ 512 B** BLE GATT attribute limit.

---

## Quick Start (ESP32-S3)

### Requirements
- ESP32-S3 board (tested on ESP32-S3-PICO-1, 8 MB Flash / 8 MB OPI PSRAM)
- `arduino-cli` with `esp32:esp32` (`3.3.12`) and `NimBLE-Arduino` (`2.5.1`)

### Build & Flash

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_multitouch
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_multitouch
```

### Usage
1. On iPhone / iPad, enable **Settings › Accessibility › Zoom = ON** (keep zoom level at **1×** — no zoom-in needed; AssistiveTouch can stay OFF).
2. Pair with **`iHIDCore-MultiTouch`** in **Settings › Bluetooth**.
3. Open the USB CDC serial console (`115200` baud) and send line commands (`0..10000` normalized coordinates):
   - `tap 5000 5000` — Single tap center
   - `swipe 5000 7000 5000 3000 260 20` — Smooth vertical swipe
   - `pinch 5000 5000 900 2800 360` — 2-finger pinch zoom-in
   - `rotate 5000 5000 2000 0 120 420` — 2-finger +120° rotation
   - `twodrag 5000 6000 5000 3500 1400 380` — 2-finger parallel drag (Apple Maps 3D tilt)
   - `starburst 5000 5000 600 3000 420` — 5-finger radial spread
   - `swirl 5000 5000 2400 120 500` — 5-finger swirl
   - `orient 1` — Switch to `.landscapeRight` transform for landscape iPad/apps (`0..3`)
   - `home` — Return to Home Screen (`Consumer 0x0040`)
   - `s` — Print BLE connection, orientation, and `sent`/`fail` counters

---

## Known Limitations & Compliance

[Touch report layouts and offline checks](docs/touch-reports.md) · Five contacts verified over BLE. The upper limit remains open.

- **Accessibility Zoom dependency**: Requires iOS **Settings › Accessibility › Zoom = ON** (at 1×). Future iOS updates could alter how Zoom routes HID Touch Screen digitizer reports.
- **Hardware identifiers & certification**: This sketch uses the `pid.codes` test-only PnP ID (`0x1209:0x0001`) strictly for local prototyping. Commercial products must obtain their own VID/PID and complete applicable Bluetooth SIG Qualification and radio regulatory certifications.

---

## iHIDCore Family

| Repository | Capability | HID Usage Page / Transport | Status |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5-finger absolute multi-touch & 4-orientation mapping | `0x0D` Digitizer + `0x0C` Consumer (BLE / USB-compatible) | Available |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | Direct UTF-16LE Unicode & Emoji input (~184 chars/s) | `0x10` Unicode (BLE / USB-compatible) | Available |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | Bidirectional Apple BCI UI scan feedback & index selection | `0x60` BCI (BLE / USB-compatible) | Available |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS notification/OTP/call client + HID `0x10` coexistence | BLE ANCS + `0x10` Unicode | Available |
| `ios-ble-hid-braille` | VoiceOver Braille display feedback *(research)* | `0x41` Braille | Planned |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | Telephony & Consumer system control matrix | `0x0B` Telephony + `0x0C` Consumer (BLE / USB-compatible) | Available |

*(Although this sketch uses **BLE HID** as the default wireless transport so the USB-C port stays free for serial control, the USB-IF HID Digitizer descriptor itself is transport-agnostic and works over USB HID as well.)*

---

## License & Commercial Use

This project is licensed under **[GNU AGPL-3.0-or-later](LICENSE)**, with **commercial licensing available separately**:

- **Open Source (`AGPL-3.0-or-later`)**: Free for personal study, local private modification, and AGPL-3.0-compatible open-source projects. Distributing modified firmware or operating a modified version over a network for users (AGPL Section 13) triggers corresponding source-code obligations under AGPL-3.0. Merely communicating with other applications over the standard HID protocol does not by itself make them AGPL derivative works.
- **Commercial Licensing**: If you wish to incorporate this firmware/code into closed-source hardware, proprietary firmware, or commercial products without AGPL-3.0 obligations, please contact the author (`@chenshaorong0118`) for a separate commercial license.
