# External BLE HID (Verified up to 12 Contacts) vs. CoreDevice Touch Reports

[简体中文](touch-reports.zh-CN.md) · [5-Contact Base Sketch](../firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino#L47-L101) · [12-Contact Compressed Sketch](../firmware/ios_ble_hid_multitouch_12/ios_ble_hid_multitouch_12.ino#L47-L107)

**Using HID descriptor compression, this repository has now verified up to 12 simultaneous independent contacts over BLE HID on an unjailbroken iPad mini (A17 Pro, iPadOS 27.3) with zero dropped frames and no ceiling reached.** On iPhone 17 Pro (iOS 27), testing currently covers up to 5 contacts (>5 contacts on iPhone remain untested). Because probing stopped voluntarily after 12 contacts passed 3/3 rounds, the true OS-level upper bound on iOS/iPadOS remains open.

## External BLE Touchscreen: Breaking Past the 512-Byte Report Map Wall

BLE GATT enforces a **512-byte** maximum attribute length for the HID Report Map characteristic.

- **Uncompressed 5-contact baseline**: In [`ios_ble_hid_multitouch.ino`](../firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino), each repeated Finger collection redeclares all Global Items, costing **57 descriptor bytes per slot** (6 payload bytes/finger, 31-byte report). Ten copies alone would require 570 bytes and fail the 512-byte GATT guard.
- **Push / Pop compressed encoding**: Common Global Items (`Usage Page=0x0D, LogMin=0, LogMax=1, ReportSize=1, ReportCount=1`) are declared once outside the Finger collections. Each Finger slot wraps its local overrides in **`Push (0xA4)` / `Pop (0xB4)`** and merges `X (0x30)` and `Y (0x31)` into a single `Report Count (2)` `Input` item. That shrinks each slot from **57 B to 40 B** (with 7-bit `Tip Pressure 0x30` + 16-bit X/Y) or **35 B** (7-bit compact X/Y).

### Real-Device Verified Layouts (iPad mini A17 Pro, iPadOS 27.3, BLE MTU = 517)

| Variant | Contacts | Slot Desc | Bytes / Finger | Report Size | Report Map | Companion Reports | Real-Device Result |
| :--- | :---: | :---: | :---: | :---: | :---: | :--- | :--- |
| 5-finger baseline | 5 | 57 B | 6 B (16-bit X/Y) | 31 B | 429 B *(w/ Kbd/Unicode)* | Consumer / Kbd / Unicode | Verified on iPhone (5/5) & iPad (2/2) |
| 8-finger (`Pad8`) | **8** | 40 B | 6 B (`Tip1+Force7, ID8, X16, Y16`) | 49 B | **472 B** | Consumer + Kbd + Unicode | **6/6, 7/7, 8/8 all hit**, `fail=0`; full 95 s live song |
| 9-finger (`Pad9`) | **9** | 40 B | 6 B (same) | 55 B | **512 B** | Consumer + Kbd + Unicode | **9-key benchmark 3/3 hit, clean lift**, `fail=0` |
| **12-finger full-precision (`MultiTouch12`)** | **12** | **40 B** | **6 B (0..10000 16-bit X/Y)** | **73 B** | **511 B** | **Touch-only** | **9/10/11/12 contacts 3/3 hit + 7+4 stacked 11-finger 3/3 hit, `fail=0`** |
| **12-finger compact (`Stage12`)** | **12** | **35 B** | **4 B (0..127 7-bit X/Y)** | **49 B** | **501 B** | **Home (`0x0C`) + 1B single-key Kbd (`0x07`)** | **Lock-screen wake → unlock → full live piece → lock verified** |

### Measured Findings & Boundaries

1. **12-contact per-round verification (`map=511, bytes=73, mtu=517, fail=0`)**:
   - Measured on landscape dual-row GarageBand (Accessibility Zoom 1×, 4/5-finger Multitasking gestures OFF) via per-key pixel luminance deltas: **9 contacts 1/1, 10 contacts 3/3, 11 contacts 3/3, 12 contacts 3/3** — zero misses, zero extras, clean lift.
   - **Hold-and-stack chord test**: Holding 7 keys for 400 ms and stacking 4 more keys to **11 simultaneous contacts** across 3 distinct orderings passed **3/3** with zero stuck contacts (`sent=46, fail=0`), followed by a full live performance emitting 11-finger concurrent frames (`lag=0.22 ms`).
2. **ATT MTU guard is required**: For 49–73 B touch notifications, negotiate `NimBLEDevice::setMTU(517)` and guard sends with `len + 3 <= ble_att_mtu(connHandle)` to avoid silent truncation on low-MTU links.
3. **Corrected iPadOS gesture boundary (exactly 3 fingers only)**: With Accessibility Zoom = 1× enabled, iPadOS intercepts/delays (~860 ms) **only an exact 3-finger touch** (Zoom's 3-finger gesture). **4 through 12 simultaneous contacts pass straight to the foreground app.** When an app requires exactly 3 simultaneous presses, placing a 4th dummy contact in a harmless blank region cleanly bypasses Zoom interception.
4. **`Tip Pressure (0x30)` observation**: Packing 7-bit `Tip Pressure (0..127)` into the former padding bits is accepted cleanly by iPadOS with zero errors, but GarageBand on iPad ignores HID pressure values (it estimates tap velocity from the device accelerometer).
5. **Upper-limit disclosure**: Testing stopped at 12 contacts by choice (a 22-contact script was drafted but never flashed or tested). This proves iPadOS BLE HID `0x0D` is neither capped at 5 nor at 10 contacts; practical limits are governed by the **512 B GATT Report Map budget, ATT MTU, and foreground app touch limits**.

## CoreDevice Virtual Touchscreen

The [published descriptor dump](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/Experiments/hid-descriptors/descriptors.txt#L1) covers UniversalHID 90.1 / CoreDevice 642.15. Its 481-byte DigitizerReport descriptor defines a 464-bit input report. Offsets below start at zero and **include** Report ID 9. They apply only to this format.

| Bytes, inclusive | Field |
| --- | --- |
| 0 | Report ID 9 |
| 1, 2 | Contact Count and Contact Count Maximum, both with logical maximum 5 |
| 3–27 | Five 5-byte slots. Each contains a 5-bit identifier (logical range 0–4), three flags and two 16-bit coordinates |
| 28–39 | Scroll collection |
| 40–44 | Five one-byte vendor fields (0xFF1A / 0xE0F4) |
| 45–52 | Eight vendor bytes (0xFF00 / 0x0102) |
| 53–57 | Swipe flags and padding |

The descriptor establishes widths and offsets. The [field analysis](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/docs/protocol.md#L1119-L1166) and [capture decoder](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/Experiments/devicehub-trace/decode.py#L85-L119) interpret the two vendor fields as per-contact identity and a little-endian remote timestamp. Keep the standard identifier in each slot separate from these identity bytes. A [published single-touch capture](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/docs/protocol.md#L1218-L1249) shows count 1 on both press and release, with Touch and InRange cleared on release. It cannot establish how the receiver uses all five identities.

## Reproduce the Offline Descriptor & Boundary Checks

Run from the repository root with Node.js 18+. The first command parses the Push/Pop compressed report map in [`ios_ble_hid_multitouch_12.ino`](../firmware/ios_ble_hid_multitouch_12/ios_ble_hid_multitouch_12.ino) (verifying `511 B <= 512 B`, stack balance, all 12 slot bit-offsets, and the `73 B` input payload) alongside the CoreDevice offset check. For the second command, save the linked plain-text descriptor dump as `descriptors.txt`.

```sh
node tools/check-touch-layout.mjs
node tools/check-touch-layout.mjs descriptors.txt
```

## What to Measure on a Device

Start with two contacts: hold one still, lift the other and press again at a new location. Then scale to 4–12 contacts, including hold-N-then-add-M stacking tests. On iPadOS with Zoom 1× enabled, avoid or explicitly log exact 3-finger transient frames. Record peak simultaneous contacts, continuity of held IDs, unexpected cancellations, and release cleanliness, along with OS version, device model, orientation, Multitasking gesture setting, and Zoom state. A successful BLE send alone does not establish how many contacts reached the app.
