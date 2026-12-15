# Five contacts in two HID report formats

[简体中文](touch-reports.zh-CN.md) · [Firmware](../firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino#L47-L101)

**Five is the tested contact count for this BLE sketch.** A separate virtual touchscreen also declares five contacts. The two devices use different descriptors. Neither measurement establishes a system-wide limit for iOS or iPadOS.

## External BLE touchscreen

The sketch defines five Finger collections. Each slot uses six bytes (tip and padding, contact ID, X and Y), followed by one shared count byte. The BLE characteristic carries 31 bytes for Report ID 1. The existing tests used Accessibility Zoom enabled at 1×. A pinch gesture alone tells us nothing about that system setting.

To experiment with more contacts, change both the collection count and the firmware limits. Each repeated collection adds **57 descriptor bytes** and **6 payload bytes**. Ten copies alone would take 570 bytes, exceeding the sketch's 512-byte report map guard. A ten-contact experiment needs a different encoding. Six or more contacts remain unverified here.

## CoreDevice virtual touchscreen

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

## Reproduce the boundary check

A six-byte write at offset 44 covers bytes 44–49. It overwrites the fifth identity byte and reaches only the first five bytes of the timestamp. This is a layout mismatch. Its effect on event delivery remains unmeasured.

Run from the repository root with Node.js 18+. The first command uses synthetic markers only. For the second, save the linked plain-text descriptor dump as `descriptors.txt`. The script reads that local file and checks the specific descriptor above.

```sh
node tools/check-touch-layout.mjs
node tools/check-touch-layout.mjs descriptors.txt
```

## What to measure on a device

Start with two contacts. Hold one still, lift the other and press again at a new location. Repeat with five, keeping four down during the change. Record peak simultaneous contacts, continuity of the held IDs and any unexpected cancellations. Compare transmitted frames with events observed by the receiving app. Use a BLE or CoreDevice baseline separately and record OS version, orientation and Zoom state. A successful send alone does not establish how many contacts arrived.
