// Copyright (C) 2026 chenshaorong0118
// SPDX-License-Identifier: AGPL-3.0-or-later
// Part of the iHIDCore family — Open-source HID capabilities for Apple devices.
// Commercial licensing available separately — see README.md and LICENSE.
//
// Standalone ESP32-S3 BLE HID 12-Finger Multi-Touch Digitizer (Full-Precision 16-bit X/Y)
// Real-device verified up to 12 simultaneous contacts (9/10/11/12-finger benchmarks +
// 7+4 stacked 11-finger chord test, 0 dropped frames) on unjailbroken iPad mini (A17 Pro,
// iPadOS 27.3) with Settings > Accessibility > Zoom = ON (1x), Multitasking gestures OFF.
// Note: >5 contacts have not yet been benchmarked on iPhone.
//
// Report Map (511 B <= 512 B BLE GATT limit via HID Global Item Push/Pop compression):
//   Report ID 1 (73 B): 12-contact HID Touch Screen Digitizer (Usage Page 0x0D, 0..10000)
//   Each slot (6 B): [Tip(1b) | TipPressure(7b), ContactID(8b), X(16b), Y(16b)]

#include <Arduino.h>
#include <math.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "nimble/nimble/host/include/host/ble_hs.h"
#include <esp_mac.h>
#include "USB.h"

static constexpr int MAX_CONTACTS = 12;
static constexpr int COORD_MAX = 10000;
static constexpr size_t TOUCH_REPORT_LEN = MAX_CONTACTS * 6 + 1;  // 73 bytes

// Orientation modes matching physical portrait touch panel axes on iOS / iPadOS:
//   0: Portrait (0 deg)
//   1: Landscape Right (charging port on right) -> (hx, hy) = (1 - y, x)
//   2: Landscape Left  (charging port on left)  -> (hx, hy) = (y, 1 - x)
//   3: Portrait Upside Down                     -> (hx, hy) = (1 - x, 1 - y)
enum Orientation : uint8_t {
  ORIENT_PORTRAIT = 0,
  ORIENT_LANDSCAPE_RIGHT = 1,
  ORIENT_LANDSCAPE_LEFT = 2,
  ORIENT_PORTRAIT_UPSIDE_DOWN = 3,
};

struct Contact {
  uint8_t id;
  uint16_t x;     // logical 0..10000 (pre-orientation)
  uint16_t y;     // logical 0..10000 (pre-orientation)
  bool tip;
  uint8_t force;  // 7-bit Tip Pressure (0..127); accepted by iPadOS, ignored by GarageBand
};

// Compressed 6-byte finger slot (40 descriptor bytes instead of 57 bytes):
// Outer globals set Usage Page=0x0D, LogMin=0, LogMax=1, ReportSize=1, ReportCount=1.
// Push (0xA4) / Pop (0xB4) restore those outer globals across all 12 finger collections,
// and X/Y share one 16-bit Report Count (2) Input item.
#define HID_TOUCH_FINGER_SLOT_12_DESC \
  0x09, 0x22,       /* Usage (Finger) */ \
  0xA1, 0x02,       /* Collection (Logical) */ \
  0xA4,             /*   Push (save outer globals) */ \
  0x09, 0x42,       /*   Usage (Tip Switch) */ \
  0x81, 0x02,       /*   Input (Data, Var, Abs) - 1 bit */ \
  0x09, 0x30,       /*   Usage (Tip Pressure) */ \
  0x75, 0x07,       /*   Report Size (7) */ \
  0x25, 0x7F,       /*   Logical Maximum (127) */ \
  0x81, 0x02,       /*   Input (Data, Var, Abs) - 7 bits */ \
  0x09, 0x51,       /*   Usage (Contact Identifier) */ \
  0x75, 0x08,       /*   Report Size (8) */ \
  0x81, 0x02,       /*   Input (Data, Var, Abs) - 8 bits */ \
  0x05, 0x01,       /*   Usage Page (Generic Desktop) */ \
  0x09, 0x30,       /*   Usage (X) */ \
  0x09, 0x31,       /*   Usage (Y) */ \
  0x75, 0x10,       /*   Report Size (16) */ \
  0x95, 0x02,       /*   Report Count (2) */ \
  0x26, 0x10, 0x27, /*   Logical Maximum (10000) */ \
  0x81, 0x02,       /*   Input (Data, Var, Abs) - 32 bits (X, Y) */ \
  0xB4,             /*   Pop (restore outer globals) */ \
  0xC0              /* End Collection */

static uint8_t multitouch12ReportMap[] = {
  // Report ID 1: 12-Contact Full-Precision Multi-Touch Digitizer (511 bytes total)
  0x05, 0x0D,               // Usage Page (Digitizer)
  0x09, 0x04,               // Usage (Touch Screen)
  0xA1, 0x01,               // Collection (Application)
  0x85, 0x01,               //   Report ID (1)
  0x15, 0x00,               //   Logical Minimum (0)
  0x25, 0x01,               //   Logical Maximum (1)
  0x75, 0x01,               //   Report Size (1)
  0x95, 0x01,               //   Report Count (1)
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  HID_TOUCH_FINGER_SLOT_12_DESC,
  0x05, 0x0D,               //   Usage Page (Digitizer)
  0x09, 0x54,               //   Usage (Contact Count)
  0x15, 0x00,               //   Logical Minimum (0)
  0x25, MAX_CONTACTS,       //   Logical Maximum (12)
  0x75, 0x08,               //   Report Size (8)
  0x95, 0x01,               //   Report Count (1)
  0x81, 0x02,               //   Input (Data, Var, Abs)
  0xC0                      // End Collection
};

static_assert(sizeof(multitouch12ReportMap) == 511, "Expected 511-byte 12-contact report map");
static_assert(sizeof(multitouch12ReportMap) <= 512, "BLE HID report map exceeds 512-byte GATT limit");

// ---------------- BLE State & Safe Lift Tracking ----------------

static NimBLEServer *bleServer = nullptr;
static NimBLEHIDDevice *bleHid = nullptr;
static NimBLECharacteristic *inTouch = nullptr;

static volatile int bleConnHandle = -1;
static volatile bool bleEncrypted = false;
static volatile uint32_t txSent = 0, txFail = 0;

static Orientation currentOrient = ORIENT_PORTRAIT;
static Contact activeDown[MAX_CONTACTS];
static int activeDownCount = 0;
static uint32_t mtWatchdogMs = 3000;  // Auto-lift stuck contacts if no frame arrives (0 = disabled)
static uint32_t lastTouchDownMs = 0;

static uint16_t clampCoord(long v) {
  if (v < 0) return 0;
  if (v > COORD_MAX) return COORD_MAX;
  return (uint16_t)v;
}

static void mapOrientation(uint16_t x, uint16_t y, uint16_t &hx, uint16_t &hy) {
  switch (currentOrient) {
    case ORIENT_LANDSCAPE_RIGHT:
      hx = (uint16_t)(COORD_MAX - y);
      hy = x;
      break;
    case ORIENT_LANDSCAPE_LEFT:
      hx = y;
      hy = (uint16_t)(COORD_MAX - x);
      break;
    case ORIENT_PORTRAIT_UPSIDE_DOWN:
      hx = (uint16_t)(COORD_MAX - x);
      hy = (uint16_t)(COORD_MAX - y);
      break;
    case ORIENT_PORTRAIT:
    default:
      hx = x;
      hy = y;
      break;
  }
}

static bool bleNotify(NimBLECharacteristic *chr, const void *data, size_t len) {
  if (bleConnHandle < 0 || !chr) return false;
  // Guard against silent truncation/drops if peer MTU has not negotiated above len + 3 (ATT header).
  uint16_t mtu = ble_att_mtu(bleConnHandle);
  if (len + 3 > mtu) {
    txFail++;
    Serial.printf("[BLE] payload %u exceeds ATT MTU %u\n", (unsigned)len, (unsigned)mtu);
    return false;
  }
  uint32_t t0 = millis();
  for (;;) {
    os_mbuf *mb = ble_hs_mbuf_from_flat(data, len);
    int rc = mb ? ble_gatts_notify_custom(bleConnHandle, chr->getHandle(), mb) : BLE_HS_ENOMEM;
    if (rc == 0) {
      txSent++;
      return true;
    }
    if (rc != BLE_HS_ENOMEM || millis() - t0 >= 100) {
      txFail++;
      Serial.printf("[BLE] notify failed rc=%d\n", rc);
      return false;
    }
    vTaskDelay(1);
  }
}

static bool sendRawContacts(const Contact *list, int count) {
  uint8_t report[TOUCH_REPORT_LEN] = {};
  if (count > MAX_CONTACTS) count = MAX_CONTACTS;
  for (int i = 0; i < count; i++) {
    uint16_t hx = 0, hy = 0;
    mapOrientation(clampCoord(list[i].x), clampCoord(list[i].y), hx, hy);
    uint8_t *slot = &report[i * 6];
    uint8_t force = list[i].force > 127 ? 127 : list[i].force;
    slot[0] = list[i].tip ? (uint8_t)(1U | (force << 1)) : 0x00;
    slot[1] = list[i].id;
    slot[2] = (uint8_t)(hx & 0xFF);
    slot[3] = (uint8_t)(hx >> 8);
    slot[4] = (uint8_t)(hy & 0xFF);
    slot[5] = (uint8_t)(hy >> 8);
  }
  report[MAX_CONTACTS * 6] = (uint8_t)count;
  return bleNotify(inTouch, report, sizeof(report));
}

static bool sendTouchFrame(const Contact *list, int count) {
  if (!list || count <= 0) {
    activeDownCount = 0;
    return sendRawContacts(nullptr, 0);
  }
  if (count > MAX_CONTACTS) count = MAX_CONTACTS;
  int down = 0;
  for (int i = 0; i < count; i++) {
    if (list[i].tip) activeDown[down++] = list[i];
  }
  activeDownCount = down;
  if (down > 0) lastTouchDownMs = millis();
  return sendRawContacts(list, count);
}

// Clean lift semantics: ALWAYS send Tip=0 at each active finger's LAST (x, y)
// before sending an empty Contact Count=0 report. Skipping this causes iOS/iPadOS
// to jump contacts toward (0, 0) on release.
static void liftAll() {
  if (activeDownCount > 0) {
    Contact lifted[MAX_CONTACTS];
    for (int i = 0; i < activeDownCount; i++) {
      lifted[i] = activeDown[i];
      lifted[i].tip = false;
      lifted[i].force = 0;
    }
    sendRawContacts(lifted, activeDownCount);
    delay(12);
    activeDownCount = 0;
  }
  sendRawContacts(nullptr, 0);
}

// ---------------- High-Level Multi-Touch Gestures ----------------

static void gestureTap(int x, int y, int holdMs = 45) {
  Contact c = {0, clampCoord(x), clampCoord(y), true, 64};
  sendTouchFrame(&c, 1);
  delay(holdMs);
  liftAll();
}

static void gestureSwipe(int x1, int y1, int x2, int y2, int ms = 260, int steps = 20) {
  if (steps < 2) steps = 2;
  bool settle = ms >= 350;
  int dt = max(8, ms / steps);
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / (float)steps;
    float p = settle ? (1.0f - (1.0f - t) * (1.0f - t)) : t;
    Contact c = {0, clampCoord(lroundf(x1 + (x2 - x1) * p)), clampCoord(lroundf(y1 + (y2 - y1) * p)), true, 64};
    sendTouchFrame(&c, 1);
    delay(dt);
  }
  if (settle) {
    // Hold briefly at the endpoint so iOS UIScrollView zeroes release velocity (prevents fling overshoot).
    Contact end = {0, clampCoord(x2), clampCoord(y2), true, 64};
    for (int k = 0; k < 3; k++) {
      sendTouchFrame(&end, 1);
      delay(40);
    }
  }
  liftAll();
}

static void gesturePinch(int cx, int cy, int r1, int r2, int ms = 360, int steps = 24) {
  if (steps < 2) steps = 2;
  int dt = max(8, ms / steps);
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / (float)steps;
    float r = r1 + (r2 - r1) * t;
    Contact c[2] = {
      {0, clampCoord(lroundf(cx - r)), clampCoord(cy), true, 64},
      {1, clampCoord(lroundf(cx + r)), clampCoord(cy), true, 64},
    };
    sendTouchFrame(c, 2);
    delay(dt);
  }
  liftAll();
}

static void gestureRotate(int cx, int cy, int radius, float deg1, float deg2, int ms = 420, int steps = 26) {
  if (steps < 2) steps = 2;
  int dt = max(8, ms / steps);
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / (float)steps;
    float rad = (deg1 + (deg2 - deg1) * t) * (float)M_PI / 180.0f;
    float dx = cosf(rad) * radius;
    float dy = sinf(rad) * radius;
    Contact c[2] = {
      {0, clampCoord(lroundf(cx - dx)), clampCoord(lroundf(cy - dy)), true, 64},
      {1, clampCoord(lroundf(cx + dx)), clampCoord(lroundf(cy + dy)), true, 64},
    };
    sendTouchFrame(c, 2);
    delay(dt);
  }
  liftAll();
}

static void gestureStarburst(int cx, int cy, int r1, int r2, int ms = 420, int fingers = MAX_CONTACTS, int steps = 25) {
  if (fingers < 1) fingers = 1;
  if (fingers > MAX_CONTACTS) fingers = MAX_CONTACTS;
  if (steps < 2) steps = 2;
  int dt = max(8, ms / steps);
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / (float)steps;
    float r = r1 + (r2 - r1) * t;
    Contact c[MAX_CONTACTS];
    for (int f = 0; f < fingers; f++) {
      float a = (float)f * (2.0f * (float)M_PI / (float)fingers) - (float)M_PI / 2.0f;
      c[f] = {(uint8_t)f, clampCoord(lroundf(cx + cosf(a) * r)), clampCoord(lroundf(cy + sinf(a) * r)), true, 64};
    }
    sendTouchFrame(c, fingers);
    delay(dt);
  }
  liftAll();
}

static void gestureSwirl(int cx, int cy, int radius, float degSpan, int ms = 500, int fingers = MAX_CONTACTS, int steps = 30) {
  if (fingers < 1) fingers = 1;
  if (fingers > MAX_CONTACTS) fingers = MAX_CONTACTS;
  if (steps < 2) steps = 2;
  int dt = max(8, ms / steps);
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / (float)steps;
    float base = degSpan * t * (float)M_PI / 180.0f;
    Contact c[MAX_CONTACTS];
    for (int f = 0; f < fingers; f++) {
      float a = base + (float)f * (2.0f * (float)M_PI / (float)fingers);
      c[f] = {(uint8_t)f, clampCoord(lroundf(cx + cosf(a) * radius)), clampCoord(lroundf(cy + sinf(a) * radius)), true, 64};
    }
    sendTouchFrame(c, fingers);
    delay(dt);
  }
  liftAll();
}

// ---------------- BLE Setup ----------------

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &info) override {
    bleConnHandle = info.getConnHandle();
    bleEncrypted = info.isEncrypted();
    activeDownCount = 0;
    Serial.printf("[BLE] connected handle=%d enc=%d\n", bleConnHandle, bleEncrypted);
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    bleConnHandle = info.getConnHandle();
    bleEncrypted = info.isEncrypted();
    Serial.printf("[BLE] auth complete handle=%d enc=%d bonded=%d mtu=%u\n",
                  bleConnHandle, bleEncrypted, info.isBonded(),
                  (unsigned)ble_att_mtu(bleConnHandle));
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int reason) override {
    Serial.printf("[BLE] disconnected reason=%d\n", reason);
    bleConnHandle = -1;
    bleEncrypted = false;
    activeDownCount = 0;
    NimBLEDevice::startAdvertising();
  }
};

static ServerCb serverCb;

static void setupBle() {
  NimBLEDevice::init("iHIDCore-MultiTouch12");
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setPower(9);
  NimBLEDevice::setSecurityAuth(true, false, true);  // bonding, Just Works, LE Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

  // Distinct random static address (XOR 0x72 vs 0x5D on 5-finger sketch) to avoid iOS GATT cache collisions.
  uint8_t mac[6], addr[6];
  esp_read_mac(mac, ESP_MAC_BT);
  for (int i = 0; i < 6; i++) addr[i] = mac[5 - i] ^ 0x72;
  addr[5] |= 0xC0;
  NimBLEDevice::setOwnAddr(addr);
  NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);

  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(&serverCb);

  bleHid = new NimBLEHIDDevice(bleServer);
  bleHid->setReportMap(multitouch12ReportMap, sizeof(multitouch12ReportMap));
  bleHid->setManufacturer("iHIDCore");
  // Test-only PnP ID (pid.codes 0x1209:0x0001, reserved for private/in-house testing).
  // Commercial hardware must obtain its own VID/PID and complete Bluetooth SIG Qualification.
  bleHid->setPnp(0x02, 0x1209, 0x0001, 0x0100);
  bleHid->setHidInfo(0, 3);

  inTouch = bleHid->getInputReport(1);
  uint8_t zero[TOUCH_REPORT_LEN] = {};
  inTouch->setValue(zero, TOUCH_REPORT_LEN);

  bleHid->setBatteryLevel(100);
  bleHid->startServices();

  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData advData, scanData;
  advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  advData.setAppearance(0x03C2);  // Pointer / Digitizer HID
  advData.addServiceUUID(NimBLEUUID(uint16_t(0x1812)));
  advData.addServiceUUID(NimBLEUUID(uint16_t(0x180F)));
  scanData.setName("iHIDCore-MultiTouch12");
  adv->setAdvertisementData(advData);
  adv->setScanResponseData(scanData);
  adv->start();
  Serial.printf("[BLE] Advertising as iHIDCore-MultiTouch12 (map=%u bytes, report=%u bytes)\n",
                (unsigned)sizeof(multitouch12ReportMap), (unsigned)TOUCH_REPORT_LEN);
}

// ---------------- Serial CLI ----------------

static void printHelp() {
  Serial.println("=== iHIDCore: BLE HID 12-Finger Multi-Touch Digitizer (Full-Precision) ===");
  Serial.println("Coordinates: 0..10000 (x=left->right, y=top->bottom), force=0..127 (default 64)");
  Serial.println("  s                                          : status (conn, enc, orient, map, mtu, sent/fail)");
  Serial.println("  orient <0|1|2|3>                           : 0=Portrait 1=LandRight 2=LandLeft 3=UpsideDown");
  Serial.println("  mt <id:x:y:tip[:force]> [...]              : raw multi-touch frame (1..12 contacts)");
  Serial.println("  tap <x> <y> [ms]                           : single tap");
  Serial.println("  swipe <x1> <y1> <x2> <y2> [ms] [n]         : smooth 1-finger swipe");
  Serial.println("  pinch <cx> <cy> <r1> <r2> [ms] [n]         : 2-finger pinch");
  Serial.println("  rotate <cx> <cy> <r> <d1> <d2> [ms]        : 2-finger arc rotation");
  Serial.println("  starburst <cx> <cy> <r1> <r2> [ms] [nFing] : N-finger radial spread (default 12)");
  Serial.println("  swirl <cx> <cy> <r> <deg> [ms] [nFing]     : N-finger swirl rotation (default 12)");
  Serial.println("  lift                                       : clean lift all active contacts");
  Serial.println("  watchdog <ms|0>                            : auto-lift stale contacts after ms (default 3000, 0=off)");
}

void setup() {
  Serial.begin(115200);
  USB.begin();
  delay(800);
  printHelp();
  setupBle();
}

static String lineBuf;

static void handleMtCommand(const char *args) {
  Contact list[MAX_CONTACTS];
  int count = 0;
  uint16_t seenMask = 0;
  const char *p = args;
  bool ok = true;

  while (*p) {
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) break;
    if (count >= MAX_CONTACTS) {
      ok = false;
      break;
    }
    int id = -1, x = -1, y = -1, tip = -1, consumed = 0;
    if (sscanf(p, "%d:%d:%d:%d%n", &id, &x, &y, &tip, &consumed) != 4 || consumed <= 0) {
      ok = false;
      break;
    }
    int force = 64, extra = 0;
    if (p[consumed] == ':') {
      if (sscanf(p + consumed, ":%d%n", &force, &extra) != 1 || extra <= 0 || force < 0 || force > 127) {
        ok = false;
        break;
      }
      consumed += extra;
    }
    if (p[consumed] != '\0' && p[consumed] != ' ' && p[consumed] != '\t') {
      ok = false;
      break;
    }
    if (id < 0 || id >= MAX_CONTACTS || (seenMask & (1U << id)) ||
        x < 0 || x > COORD_MAX || y < 0 || y > COORD_MAX || (tip != 0 && tip != 1)) {
      ok = false;
      break;
    }
    seenMask |= (uint16_t)(1U << id);
    list[count++] = {(uint8_t)id, (uint16_t)x, (uint16_t)y, tip == 1, (uint8_t)force};
    p += consumed;
  }

  if (!ok || count == 0) {
    Serial.println("[ERR] usage: mt id:x:y:tip[:force] ... (1..12 unique ids 0..11)");
    return;
  }
  if (!sendTouchFrame(list, count)) {
    Serial.println("[ERR] notify failed");
    return;
  }
  Serial.printf("[OK] mt %d\n", count);
}

static void handleLine(String cmd) {
  cmd.trim();
  if (!cmd.length()) return;

  if (cmd == "s") {
    Serial.printf("[STATUS] conn=%d enc=%d orient=%u map=%u sent=%lu fail=%lu mtu=%u fingers=%u bytes=%u wd=%lu\n",
                  bleConnHandle, bleEncrypted, (unsigned)currentOrient,
                  (unsigned)sizeof(multitouch12ReportMap),
                  (unsigned long)txSent, (unsigned long)txFail,
                  (unsigned)(bleConnHandle < 0 ? 0 : ble_att_mtu(bleConnHandle)),
                  (unsigned)MAX_CONTACTS, (unsigned)TOUCH_REPORT_LEN, (unsigned long)mtWatchdogMs);
    return;
  }
  if (cmd.startsWith("watchdog ")) {
    long wd = -1;
    if (sscanf(cmd.c_str(), "watchdog %ld", &wd) == 1 && wd >= 0 && wd <= 60000) {
      mtWatchdogMs = (uint32_t)wd;
      Serial.printf("[OK] watchdog=%lu\n", (unsigned long)mtWatchdogMs);
    }
    return;
  }
  if (cmd == "h" || cmd == "?") {
    printHelp();
    return;
  }
  if (cmd.startsWith("orient ")) {
    int o = 0;
    if (sscanf(cmd.c_str(), "orient %d", &o) == 1 && o >= 0 && o <= 3) {
      currentOrient = (Orientation)o;
      Serial.printf("[OK] orient=%d\n", o);
    }
    return;
  }
  if (bleConnHandle < 0) {
    Serial.println("[ERR] BLE not connected");
    return;
  }
  if (cmd == "lift") {
    liftAll();
    Serial.println("[OK] lifted");
  } else if (cmd.startsWith("mt ")) {
    handleMtCommand(cmd.c_str() + 3);
  } else if (cmd.startsWith("tap ")) {
    int x = 5000, y = 5000, ms = 45;
    if (sscanf(cmd.c_str(), "tap %d %d %d", &x, &y, &ms) >= 2) {
      gestureTap(x, y, ms);
      Serial.printf("[OK] tap (%d,%d)\n", x, y);
    }
  } else if (cmd.startsWith("swipe ")) {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0, ms = 260, n = 20;
    if (sscanf(cmd.c_str(), "swipe %d %d %d %d %d %d", &x1, &y1, &x2, &y2, &ms, &n) >= 4) {
      gestureSwipe(x1, y1, x2, y2, ms, n);
      Serial.println("[OK] swipe");
    }
  } else if (cmd.startsWith("pinch ")) {
    int cx = 5000, cy = 5000, r1 = 900, r2 = 2800, ms = 360, n = 24;
    if (sscanf(cmd.c_str(), "pinch %d %d %d %d %d %d", &cx, &cy, &r1, &r2, &ms, &n) >= 4) {
      gesturePinch(cx, cy, r1, r2, ms, n);
      Serial.println("[OK] pinch");
    }
  } else if (cmd.startsWith("rotate ")) {
    int cx = 5000, cy = 5000, r = 2000, ms = 420;
    float d1 = 0, d2 = 90;
    if (sscanf(cmd.c_str(), "rotate %d %d %d %f %f %d", &cx, &cy, &r, &d1, &d2, &ms) >= 5) {
      gestureRotate(cx, cy, r, d1, d2, ms);
      Serial.println("[OK] rotate");
    }
  } else if (cmd.startsWith("starburst ")) {
    int cx = 5000, cy = 5000, r1 = 600, r2 = 3000, ms = 420, nf = MAX_CONTACTS;
    if (sscanf(cmd.c_str(), "starburst %d %d %d %d %d %d", &cx, &cy, &r1, &r2, &ms, &nf) >= 4) {
      gestureStarburst(cx, cy, r1, r2, ms, nf);
      Serial.printf("[OK] starburst (%d fingers)\n", nf);
    }
  } else if (cmd.startsWith("swirl ")) {
    int cx = 5000, cy = 5000, r = 2400, ms = 500, nf = MAX_CONTACTS;
    float deg = 120;
    if (sscanf(cmd.c_str(), "swirl %d %d %d %f %d %d", &cx, &cy, &r, &deg, &ms, &nf) >= 4) {
      gestureSwirl(cx, cy, r, deg, ms, nf);
      Serial.printf("[OK] swirl (%d fingers)\n", nf);
    }
  } else {
    Serial.printf("Unknown: %s\n", cmd.c_str());
  }
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (lineBuf.length()) {
        handleLine(lineBuf);
        lineBuf = "";
      }
    } else if (lineBuf.length() < 512) {
      lineBuf += c;
    }
  }
  if (mtWatchdogMs > 0 && activeDownCount > 0 && bleConnHandle >= 0 &&
      (uint32_t)(millis() - lastTouchDownMs) >= mtWatchdogMs) {
    liftAll();
    Serial.println("[WD] auto-lifted stale contacts");
  }
  delay(5);
}
