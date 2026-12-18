# ios-ble-hid-multitouch

[English](README.md) | [简体中文](README.zh-CN.md)

> **Part of `iHIDCore`** — *Open-source HID capabilities for Apple devices.*

**Native 1:1 absolute positioning and multi-touch over standard BLE HID (`Usage Page 0x0D`) on unjailbroken iOS & iPadOS using an ESP32-S3 — verified up to 5 fingers on iPhone and up to 12 simultaneous independent contacts on iPad mini (A17 Pro) via HID `Push/Pop` descriptor compression (zero drops, ceiling not yet reached) — zero AssistiveTouch cursor, zero calibration, 4-orientation landscape support (≤ 0.2 pt error), and native Home Screen navigation (~100 ms).**

> Real-device verified on unjailbroken **iPhone 17 Pro (iOS 27, verified to 5 contacts)** and **iPad mini (A17 Pro, iPadOS 27.3, verified to 12 contacts)** with **Settings › Accessibility › Zoom = ON (1×)** (`NimBLE-Arduino 2.5.1`, `esp32:esp32 3.3.12`).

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
| **This Project: HID Touch Digitizer (`0x0D`)** | **1:1 native screen coordinates (0..10000), zero calibration** | **Verified up to 12 simultaneous `UITouch` contacts (iPad) / 5 (iPhone)** | **No AssistiveTouch cursor, zero stuck input, native pinch / rotate / 3D tilt / multi-finger chords & gestures** |

When **Settings › Accessibility › Zoom** is enabled (kept at **1×** — no magnification needed), iOS / iPadOS delivers standard HID Touch Screen Digitizer (`Usage Page 0x0D`, `Usage 0x04`) reports as genuine multi-touch `UITouch` / `PointerEvent(pointerType: "touch")` events rather than mouse pointer events.

---

## How It Works (Why Zoom = 1×?)

A common misconception is that this project uses the Zoom lens/magnifier UI to move or click. **It does not.**

- **Zoom (1×) is only a system gate**: Normally, iOS ignores incoming HID Touch Screen Digitizer (`Usage Page 0x0D, Usage 0x04`) reports from external BLE/USB peripherals. When **Accessibility › Zoom** is switched ON (even at **1×**, with zero visual magnification), iOS activates its accessibility digitizer routing path and translates incoming HID Touch Screen reports directly into native `UITouch` events delivered to the foreground app.
- **No pointer movement is needed — every frame carries absolute finger contacts**:
  - **5-contact base sketch ([`firmware/ios_ble_hid_multitouch`](firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino))**: 31-byte frame (`5 × 6 B` slots + `1 B` count) plus Report ID 2 Consumer Control for native Home Screen.
  - **12-contact compressed full-precision sketch ([`firmware/ios_ble_hid_multitouch_12`](firmware/ios_ble_hid_multitouch_12/ios_ble_hid_multitouch_12.ino))**: Reuses outer HID Global Items via `Push (0xA4)` / `Pop (0xB4)` and merges `X/Y` into a single `Report Count (2)` `Input` item, cutting each slot from **57 B to 40 B** and fitting **12 full-precision 16-bit contacts into a 511 B ≤ 512 B BLE GATT Report Map** (73-byte report over BLE MTU 517).
  - **Tap & focus a text field**: Send `Tip=1` at `(x, y)` → hold ~45 ms → send `Tip=0` at the same `(x, y)` → send `ContactCount=0`.
  - **Multi-touch (`pinch`, `rotate`, 5–12 finger chords)**: Populate 2–12 contact slots in the same frame.
- **Typing into the focused field**: This repo handles **touch & focus (`0x0D`)**; to inject arbitrary text/Chinese/Emoji once focused, pair it with sibling repo **[`ios-ble-hid-unicode`](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** (`Usage Page 0x10`) or a standard HID keyboard (`0x07`).

```mermaid
flowchart LR
    A["ESP32-S3<br/>BLE HID Digitizer (0x0D)<br/>31 B (5-finger) / 73 B (12-finger)"] -->|"Tip=1 / (x,y) / ContactID"| B["iOS / iPadOS HID Pipeline<br/>(Unlocked by Zoom = ON at 1×)"]
    B -->|"Native UITouch<br/>(no cursor, no zoom-in)"| C["Foreground App<br/>(Tap / Swipe / 5–12 Finger Chords)"]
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

*(Note: >5 simultaneous contacts have not yet been tested on iPhone.)*

### 2. iPad mini (A17 Pro, iPadOS 27.3): 4-Orientation Mapping & 6–12 Finger Verification

Tested in landscape (`1133×744` logical, `744×1133` physical panel, Accessibility Zoom = ON 1×, 4/5-finger Multitasking gestures OFF):

- **Fixed physical portrait axes**: iPadOS does not auto-rotate HID Touch Screen axes. Applying the exact inverse transforms below landed within **≤ 0.2 pt** across all 4 screen targets in both landscape orientations:
  - `orient 0` (`.portrait`): `(hx, hy) = (x, y)`
  - `orient 1` (`.landscapeRight`, charging port on right): `(hx, hy) = (10000 - y, x)`
  - `orient 2` (`.landscapeLeft`, charging port on left): `(hx, hy) = (y, 10000 - x)`
  - `orient 3` (`.portraitUpsideDown`): `(hx, hy) = (10000 - x, 10000 - y)`
- **6–12 contact real-device results (BLE `MTU=517`, per-key luminance verification in dual-row GarageBand)**:

| Descriptor Layout | Contacts | Per-Finger Encoding | Report Size | Report Map | Companion Reports | Real-Device Result |
| :--- | :---: | :---: | :---: | :---: | :--- | :--- |
| 8-finger compressed | **8** | 6 B (16-bit X/Y + 7-bit pressure) | 49 B | **472 B** | Home / Kbd / Unicode | **6/6, 7/7, 8/8 all hit, `fail=0`**; full 95 s live song |
| 9-finger compressed | **9** | 6 B (same) | 55 B | **512 B** | Home / Kbd / Unicode | **9-key benchmark 3/3 hit, clean lift, `fail=0`** |
| **12-finger full-precision (this repo)** | **12** | **6 B (0..10000 16-bit)** | **73 B** | **511 B** | **Touch-only** | **9 (1/1), 10/11/12 (3/3 each) all hit; 7+4 stacked 11-finger 3/3 hit, `fail=0`** |
| 12-finger compact | **12** | 4 B (0..127 7-bit X/Y) | 49 B | **501 B** | Home + 1B wake/unlock Kbd | **Lock-screen wake → unlock → full live piece → lock verified** |

- **Important Correction (iPadOS Zoom gesture boundary)**:
  - On iPadOS with Zoom = 1× (and Multitasking gestures OFF), **only an exact 3-finger touch** is intercepted/delayed (~860 ms) by Zoom's 3-finger gesture.
  - **4 through 12 simultaneous contacts reach the foreground app cleanly with zero interception!**
  - **Workaround for exact 3-finger inputs**: Add a 4th dummy contact in an inert blank screen region whenever you need exactly 3 active points to bypass Zoom interception cleanly.
- **Upper-limit boundary**: Probing stopped voluntarily after 12 contacts passed 3/3 rounds (already beyond the 10–11 point capacitive ceiling often cited for iPads, with zero drops). The true OS-level maximum remains open; practical capacity is governed by the 512 B GATT Report Map budget, BLE ATT MTU, and foreground app limits.

---

## 7 Hardware Engineering Takeaways

1. **Clean lift semantics prevent top-left corner jumps**: Always send a release frame with `Tip Switch = 0` at each active finger's **last `(x, y)`** coordinate, wait ~12 ms, and *then* send an empty `Contact Count = 0` frame.
2. **Use `Push (0xA4)` / `Pop (0xB4)` to break the 512-byte Report Map wall**: Sharing outer globals and merging `X/Y` into `Report Count (2)` shrinks each slot from 57 B to 40 B (16-bit coords) or 35 B (7-bit coords), fitting 12 full-precision fingers inside 511 B.
3. **Guard BLE ATT MTU and widen contact masks**: A 12-contact full-precision report is 73 bytes. Negotiate `NimBLEDevice::setMTU(517)`, verify `len + 3 <= ble_att_mtu(conn)` before notifying, use `uint16_t` for `seenMask`, and size serial line buffers to `≥ 512 B`.
4. **Avoid exact 3-finger frames on iPadOS**: Under Zoom 1×, 1/2/4..12 fingers pass directly to apps while exact 3-finger frames trigger Zoom; inject a 4th dummy contact in a blank area when 3 points are required.
5. **Portrait physical axis mapping on iPadOS/landscape apps**: Always transform logical screen coordinates into the physical portrait panel frame (`orient 0..3`).
6. **GATT Report Map caching on iOS**: iOS caches a bonded device's BLE HID Report Map. When changing descriptors, use a distinct random static BLE address or **Forget Device + re-pair** in Settings › Bluetooth.
7. **`Tip Pressure (0x30)` & `ios-ble-hid-unicode` coexistence**: Packing 7-bit pressure into the former padding bits is accepted cleanly by iPadOS (though GarageBand ignores HID pressure); 5–9 finger compressed layouts still leave room for Consumer + Keyboard + `0x10` Unicode inside 512 B.

---

## Quick Start (ESP32-S3)

### Requirements
- ESP32-S3 board (tested on ESP32-S3-PICO-1 & ESP32-S3 dev boards)
- `arduino-cli` with `esp32:esp32` (`3.3.12`) and `NimBLE-Arduino` (`2.5.1`)

### Build & Flash

**Option 1: 5-finger base sketch (includes native `Consumer 0x0040` Home Screen)**

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_multitouch
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_multitouch
```

**Option 2: 12-finger compressed full-precision sketch (511 B map / 73 B report / raw `mt` frames)**

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=4M,PSRAM=disabled,PartitionScheme=huge_app"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_multitouch_12
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_multitouch_12
```

### Usage
1. On iPhone / iPad, enable **Settings › Accessibility › Zoom = ON** (keep zoom level at **1×**; on iPad, disable 4/5-finger Multitasking gestures for multi-touch tests; AssistiveTouch can stay OFF).
2. Pair with **`iHIDCore-MultiTouch`** (5-finger) or **`iHIDCore-MultiTouch12`** (12-finger) in **Settings › Bluetooth**.
3. Open the USB CDC serial console (`115200` baud) and send line commands (`0..10000` normalized coordinates):
   - `tap 5000 5000` — Single tap center
   - `swipe 5000 7000 5000 3000 260 20` — Smooth vertical swipe
   - `pinch 5000 5000 900 2800 360` — 2-finger pinch zoom-in
   - `rotate 5000 5000 2000 0 120 420` — 2-finger +120° rotation
   - `twodrag 5000 6000 5000 3500 1400 380` — 2-finger parallel drag (5-finger sketch, Apple Maps 3D tilt)
   - `starburst 5000 5000 600 3000 420` — Multi-finger radial spread (12-finger sketch accepts optional `[nFing]`, default 12)
   - `swirl 5000 5000 2400 120 500` — Multi-finger swirl (12-finger sketch accepts optional `[nFing]`, default 12)
   - `mt 0:2000:5000:1 1:4000:5000:1 2:6000:5000:1 3:8000:5000:1` — Raw multi-touch frame on 12-finger sketch (`id:x:y:tip[:force]`, 1..12 contacts)
   - `orient 1` — Switch to `.landscapeRight` transform for landscape iPad/apps (`0..3`)
   - `home` — Return to Home Screen (5-finger sketch, `Consumer 0x0040`)
   - `lift` — Clean lift all active contacts
   - `s` — Print BLE connection, orientation, report map size, MTU, and `sent`/`fail` counters

---

## Known Limitations & Compliance

[Touch report layouts, 12-finger benchmarks & offline checks](docs/touch-reports.md) · Up to 12 simultaneous contacts verified on iPad mini (A17 Pro) with zero drops; up to 5 verified on iPhone. The true OS upper limit remains open.

- **Accessibility Zoom dependency**: Requires iOS / iPadOS **Settings › Accessibility › Zoom = ON** (at 1×). Future OS updates could alter how Zoom routes HID Touch Screen digitizer reports.
- **Hardware identifiers & certification**: This sketch uses the `pid.codes` test-only PnP ID (`0x1209:0x0001`) strictly for local prototyping. Commercial products must obtain their own VID/PID and complete applicable Bluetooth SIG Qualification and radio regulatory certifications.

---

## iHIDCore Family

| Repository | Capability | HID Usage Page / Transport | Status |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5–12 finger absolute multi-touch & 4-orientation mapping | `0x0D` Digitizer + `0x0C` Consumer (BLE / USB-compatible) | Available |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | Direct UTF-16LE Unicode & Emoji input (~184 chars/s) | `0x10` Unicode (BLE / USB-compatible) | Available |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | Bidirectional Apple BCI UI scan feedback & index selection | `0x60` BCI (BLE / USB-compatible) | Available |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS notification/OTP/call client + HID `0x10` coexistence | BLE ANCS + `0x10` Unicode | Available |
| `ios-ble-hid-braille` | VoiceOver Braille display feedback *(research)* | `0x41` Braille | Planned |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | Telephony & Consumer system control matrix | `0x0B` Telephony + `0x0C` Consumer (BLE / USB-compatible) | Available |

*(Although these sketches use **BLE HID** as the default wireless transport so the USB-C port stays free for serial control, the USB-IF HID Digitizer descriptor itself is transport-agnostic and works over USB HID as well.)*

---

## License & Commercial Use

This project is licensed under **[GNU AGPL-3.0-or-later](LICENSE)**, with **commercial licensing available separately**:

- **Open Source (`AGPL-3.0-or-later`)**: Free for personal study, local private modification, and AGPL-3.0-compatible open-source projects. Distributing modified firmware or operating a modified version over a network for users (AGPL Section 13) triggers corresponding source-code obligations under AGPL-3.0. Merely communicating with other applications over the standard HID protocol does not by itself make them AGPL derivative works.
- **Commercial Licensing**: If you wish to incorporate this firmware/code into closed-source hardware, proprietary firmware, or commercial products without AGPL-3.0 obligations, please contact the author (`@chenshaorong0118`) for a separate commercial license.
