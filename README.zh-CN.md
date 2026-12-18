# ios-ble-hid-multitouch

[English](README.md) | [简体中文](README.zh-CN.md)

> **隶属于 `iHIDCore` 技术体系** — *Open-source HID capabilities for Apple devices.*

**基于 ESP32-S3 与标准 BLE HID（`Usage Page 0x0D`）实现免越狱 iOS / iPadOS 原生 1:1 绝对定位与多点触控——iPhone 实测 5 指，iPad mini（A17 Pro）通过 HID `Push/Pop` 描述符压缩已实测突破至 12 指同时独立触点（0 丢包、未触顶）—— 无需 AssistiveTouch 光标、零校准、内置 iPad 4 方向横竖屏映射（落点误差 ≤ 0.2 pt）、原生回主屏（~100 ms）。**

> 已在免越狱 **iPhone 17 Pro（iOS 27，实测至 5 指）** 与 **iPad mini（A17 Pro，iPadOS 27.3，实测至 12 指）** 上真机验证（仅需开启 **设置 › 辅助功能 › 缩放 = 开（1×）**，`NimBLE-Arduino 2.5.1`，`esp32:esp32 3.3.12`）。

---

## 真机一镜到底演示

在免越狱 **iPhone 17 Pro（iOS 27）** 上通过 BLE HID 实录（仅开启 **缩放 1×**，关闭 AssistiveTouch，零校准）：
1. **Safari 5 指触控探针**：双指缩放 → 双指 90° 旋转 → 5 指星爆扩散 → 5 指漩涡旋转（`Peak simultaneous: 5`，`pointerType="touch"`）。
2. **自动切 App**：底部 Home 条右滑直入 Apple 地图。
3. **Apple 地图真多指操作**：双指放大 → 旋转 +120° → 双指 3D 俯仰 → 回正北向 → 双指回 2D 平面 → 双指缩小。

https://github.com/user-attachments/assets/e034ce63-8705-4356-81f0-5c525b7399fe

---

## 为什么这件事很重要？

传统免越狱 iOS 硬件操控依赖外接鼠标 + **AssistiveTouch（辅助触控）**，存在明显天花板：

| 方案 | 坐标定位 | 多指手势 | 核心痛点 |
| :--- | :--- | :--- | :--- |
| **相对 HID 鼠标** | 需回零与屏幕比例校准 | 仅单指指针 | 累积漂移、移动慢、无法双指缩放/旋转、屏幕残留辅助圆点/光标 |
| **绝对 HID 鼠标（BLE）** | 依赖 AssistiveTouch 1:1 | 仅单指指针 | BLE 下易触发系统手势延迟或卡死；仍无法多指 |
| **本方案：HID 触控屏 Digitizer（`0x0D`）** | **原生 1:1 屏幕坐标（0..10000），零校准** | **实测最高 12 指同时 `UITouch` 触点（iPad）/ 5 指（iPhone）** | **零辅助触控光标、零卡死，原生支持缩放 / 旋转 / 3D 俯仰 / 多指和弦与手势** |

开启 **设置 › 辅助功能 › 缩放**（保持 **1×** 无需任何放大）后，iOS / iPadOS 会将标准 HID 触控屏描述符（`Usage Page 0x0D`, `Usage 0x04`）直接派发为原生多点 `UITouch` / `PointerEvent(pointerType: "touch")`。

---

## 底层原理解析（为什么只要开 1× 缩放就行？）

很多人第一次看到“开启缩放”会误以为是用放大镜去移动和点击——**完全不是！**

- **缩放（1×）只是开启系统路由的“门阀开关”**：默认情况下，iOS 会丢弃外部蓝牙/USB HID 触控屏（`Usage Page 0x0D, Usage 0x04`）发来的报告。但只要打开 **辅助功能 › 缩放**（倍率保持 **1×**，画面零放大、零视觉变化），iOS 的辅助触控事件路由管线会被激活，直接把外设发来的标准 HID 触控屏报告翻译为**真手指 `UITouch` 事件**派发给前台 App。
- **不需要“移动鼠标光标”——每一帧直接发送绝对坐标手指状态**：
  - **5 指基础版（[`firmware/ios_ble_hid_multitouch`](firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino)）**：每帧 31 字节（含 5 个 6 B 槽位 + 1 B 计数），另带 Report ID 2 Consumer Control 回主屏。
  - **12 指压缩满精度版（[`firmware/ios_ble_hid_multitouch_12`](firmware/ios_ble_hid_multitouch_12/ios_ble_hid_multitouch_12.ino)）**：利用 HID Global Item 外层复用 + `Push (0xA4)` / `Pop (0xB4)` + `X/Y` 合并 `Report Count (2)`，将每槽描述符从 **57 B 压至 40 B**，在 **511 B ≤ 512 B** BLE GATT Report Map 限制内塞入 **12 根 16 位满精度手指**（单帧 73 字节，经 BLE MTU 517 发送）。
  - **点击 & 激活输入框**：在目标坐标 `(x, y)` 发 `Tip=1` → 保持 ~45 ms → 在同一 `(x, y)` 发 `Tip=0` → 发 `ContactCount=0`。
  - **多指手势与并发按压**：在同一帧报告里同时填入 2–12 个 `ContactID` 即可。
- **聚焦后的文字输入**：本仓库专注**触控与聚焦（`0x0D`）**；点击激活输入框后，如需输入任意中英文与 Emoji，配合同家族兄弟库 **[`ios-ble-hid-unicode`](https://github.com/chenshaorong0118/ios-ble-hid-unicode)**（`Usage Page 0x10`）或标准 HID 键盘（`0x07`）即可完成全链路。

```mermaid
flowchart LR
    A["ESP32-S3<br/>BLE HID 触控屏 (0x0D)<br/>31 B (5指) / 73 B (12指压缩)"] -->|"Tip=1 / (x,y) / ContactID"| B["iOS / iPadOS HID 管线<br/>(由 Zoom=1× 打开路由门阀)"]
    B -->|"原生 UITouch<br/>(无光标、无放大)"| C["前台 App<br/>(点击 / 滑动 / 5~12指并发)"]
    D["可选：HID Unicode (0x10)<br/>ios-ble-hid-unicode"] -.->|"直接输入 UTF-16LE 文字"| C
```

---

## 真机实测数据

### 1. iPhone 17 Pro（iOS 27，BLE HID，缩放 1×）

| 测试项 | 独立 `pointerId` 数 | 峰值同时触点数 | 实测结果 |
| :--- | :---: | :---: | :--- |
| 单击（`5000, 5000`） | 1 | 1 (`touch`) | `nx=5000`（水平误差 0 px），82 ms |
| 单指滑动（`5000,6800 → 5000,3200`） | 1 | 1 (`touch`) | 20 帧平滑 `touchmove`，抬手干净 |
| 双指放大（`r: 900 → 3000`） | **2** | **2** (`touch`) | 每指 25–26 帧对称轨迹，抬手干净 |
| 双指 90° 旋转 | **2** | **2** (`touch`) | 每指 26–27 帧圆弧轨迹，抬手干净 |
| 3 / 4 / 5 指同时点击 | **3–5** | **3–5** (`touch`) | 全部触点精准落点与抬起 |
| 5 指星爆扩散 | **5** | **5** (`touch`) | **全部 5 指 26/26 帧零丢包** |
| Apple 地图实测（`162` 帧报告） | **2** | **2** (`touch`) | 缩放、±120° 旋转、3D 俯仰与回平（`fail=0`） |
| 原生回主屏（`Consumer 0x0040`） | — | — | ~100 ms 直返主屏幕 |

*(注：iPhone 上尚未测试 6 指及以上。)*

### 2. iPad mini（A17 Pro，iPadOS 27.3）：4 方向横竖屏 & 6–12 指突破实测

在横屏（`1133×744` 逻辑分辨率，`744×1133` 物理竖屏面板，开启缩放 1×，关闭四指/五指多任务手势）下验证：

- **固定物理竖屏轴**：iPadOS 不会自动旋转 HID 触控屏坐标轴。应用以下 4 方向逆变换后，双横屏 4 角靶点落点误差均 **≤ 0.2 pt**：
  - `orient 0`（竖屏）：`(hx, hy) = (x, y)`
  - `orient 1`（右横屏，充电口在右）：`(hx, hy) = (10000 - y, x)`
  - `orient 2`（左横屏，充电口在左）：`(hx, hy) = (y, 10000 - x)`
  - `orient 3`（倒置竖屏）：`(hx, hy) = (10000 - x, 10000 - y)`
- **6–12 指真机实测结果（BLE `MTU=517`，GarageBand 双排琴键逐像素灰度复算）**：

| 描述符布局 | 触点数 | 每指编码 | 单帧报告 | Report Map | 附带报告 | 真机实测表现 |
| :--- | :---: | :---: | :---: | :---: | :--- | :--- |
| 8 指压缩 | **8** | 6 B（16 位 X/Y + 7 位压力） | 49 B | **472 B** | Home / 键盘 / Unicode | **6/6、7/7、8/8 全亮，`fail=0`**；完整演奏 95s 曲目 |
| 9 指压缩 | **9** | 6 B（同上） | 55 B | **512 B** | Home / 键盘 / Unicode | **9 键基准 3/3 全亮无残留，`fail=0`** |
| **12 指满精度（本仓示例）** | **12** | **6 B（0..10000 满精度）** | **73 B** | **511 B** | **纯触控** | **9 指 1/1、10/11/12 指各 3/3 全命中；7+4 叠加 11 指 3/3 全命中，`fail=0`** |
| 12 指紧凑型 | **12** | 4 B（0..127 7 位坐标） | 49 B | **501 B** | Home + 1B 唤醒解锁键盘 | **锁屏唤醒 → 解锁 → 完整演奏 → 锁屏实测通过** |

- **重要勘误（iPadOS Zoom 手势边界）**：
  - 在开启缩放 1×（关闭系统多任务手势）的 iPadOS 上，被 Zoom 拦截/延迟（~860 ms）的**仅仅是「恰好 3 指」**（系统三指缩放手势）；
  - **4、5、6、7、8、9、10、11、12 指全部正常直达前台 App！**
  - **实用绕过技巧**：当业务场景恰好需要同时按 3 个点时，只需在屏幕无害空白区顺手补发**第 4 个辅助触点**避开“恰好 3 指”状态，即可零延迟直达 App。
- **上限事实边界**：我们在 12 指 3/3 全部通过后主动停止了探测（已超过 iPad 物理电容屏常称的 10–11 点触控，且在 12 指仍 0 丢包未触顶）；iPadOS 真正的系统硬上限尚未触及，当前主要受限于 512 B Report Map 编码、BLE MTU 与前台 App 自身的多指上限。

---

## 7 条关键工程避坑

1. **安全抬手语义（防止释放时跳向左上角）**：抬手时必须先在每个活跃触点的**最后 `(x, y)` 坐标**发送 `Tip Switch = 0`，等待 ~12 ms 后再发送 `Contact Count = 0` 空报告；直接归零清屏会导致 iOS/iPadOS 在抬手瞬间向 `(0, 0)` 误拉动。
2. **用 `Push (0xA4)` / `Pop (0xB4)` 突破 512 B 描述符墙**：每槽共享外层全局项并合并 `X/Y` 为 `Report Count (2)`，可将每槽从 57 B 压到 40 B（16 位坐标）或 35 B（7 位坐标），在 512 B GATT 限制内跑满 12 指。
3. **高指并发必须校验 ATT MTU & 扩宽查重掩码**：12 指满精度单帧 73 B，需协商 `NimBLEDevice::setMTU(517)` 并在发包前守卫 `len + 3 <= ble_att_mtu(conn)`；`seenMask` 须从 `uint8_t` 扩为 `uint16_t`，串口行缓冲须放宽至 `≥ 512 B`。
4. **iPadOS 避开「恰好 3 指」瞬态**：Zoom 1× 下 1/2/4..12 指均直达 App，唯独恰好 3 指会撞上 Zoom 手势；三点并发时在空白区补第 4 点即可完美规避。
5. **横屏 / iPadOS 必须做物理竖屏逆变换**：直接切换 `orient 0..3` 即可零校准适配所有屏幕方向。
6. **iOS 蓝牙 GATT Report Map 缓存**：开发阶段修改 HID 描述符后，必须更改随机 BLE 地址或在蓝牙设置里**忽略此设备后重新配对**，否则 iOS 会沿用旧缓存。
7. **`Tip Pressure (0x30)` 兼容性与 `ios-ble-hid-unicode` 合体**：复用 7 位填充位上报压力值会被 iPadOS 正常接收（但 GarageBand 等 App 忽略 HID 压力）；5–9 指均可与 Consumer / Keyboard / `0x10` Unicode 共存于单份 ≤512 B 描述符内。

---

## 快速复现（ESP32-S3）

### 环境要求
- ESP32-S3 开发板（实测：ESP32-S3-PICO-1 / 嘉立创 ESP32-S3 开发板）
- `arduino-cli` + `esp32:esp32`（`3.3.12`）+ `NimBLE-Arduino`（`2.5.1`）

### 编译与烧录

**选项 1：5 指基础版（含原生 `Consumer 0x0040` 回主屏）**

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_multitouch
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_multitouch
```

**选项 2：12 指满精度压缩版（511 B Report Map / 73 B 报告 / `mt` 原始并发帧）**

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=4M,PSRAM=disabled,PartitionScheme=huge_app"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_multitouch_12
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_multitouch_12
```

### 使用方法
1. 在 iPhone / iPad 开启 **设置 › 辅助功能 › 缩放 = 开**（保持 **1×** 即可；iPad 测多指建议关闭系统四指/五指多任务手势；AssistiveTouch 可关闭）。
2. 在 **设置 › 蓝牙** 中配对连接 **`iHIDCore-MultiTouch`**（5 指版）或 **`iHIDCore-MultiTouch12`**（12 指版）。
3. 打开 USB CDC 串口（`115200` 波特率），按行发送指令（坐标 `0..10000`）：
   - `tap 5000 5000` — 单击屏幕中心
   - `swipe 5000 7000 5000 3000 260 20` — 平滑竖向滑动
   - `pinch 5000 5000 900 2800 360` — 双指放大
   - `rotate 5000 5000 2000 0 120 420` — 双指旋转 +120°
   - `twodrag 5000 6000 5000 3500 1400 380` — 双指平行拖动（仅 5 指版，地图 3D 俯仰）
   - `starburst 5000 5000 600 3000 420` — 多指星爆扩散（12 指版可加 `[nFing]` 参数，默认 12）
   - `swirl 5000 5000 2400 120 500` — 多指漩涡旋转（12 指版可加 `[nFing]` 参数，默认 12）
   - `mt 0:2000:5000:1 1:4000:5000:1 2:6000:5000:1 3:8000:5000:1` — 12 指版原始多指并发帧（`id:x:y:tip[:force]`，支持 1..12 指）
   - `orient 1` — 切换为右横屏映射（`0..3`）
   - `home` — 原生回主屏（仅 5 指版，`Consumer 0x0040`）
   - `lift` — 安全抬起所有活跃触点
   - `s` — 查看 BLE 连接状态、方向、Report Map 字节数、MTU 与 `sent`/`fail` 计数

---

## 已知限制与合规说明

[触屏报告布局、12 指压缩实测与离线检查](docs/touch-reports.zh-CN.md) · 已在 iPad mini（A17 Pro）验证最高 12 指同时触控（0 丢包未触顶）；iPhone 上目前实测至 5 指；系统真实硬上限仍开放待测。

- **依赖辅助功能缩放开关**：需开启 iOS/iPadOS **设置 › 辅助功能 › 缩放 = 开（1×）**。苹果未来系统更新可能调整该路由策略。
- **硬件标识与认证合规**：示例固件中的 PnP ID（`0x1209:0x0001`，来自 `pid.codes`）仅限个人原型测试。任何商业硬件产品必须申请自有 VID/PID，并自行完成蓝牙 SIG 认证（QDID）及无线电合规认证。

---

## `iHIDCore` 开源矩阵

| 仓库 | 核心能力 | HID Usage Page / 传输 | 状态 |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5–12 指绝对多点触控与 4 方向映射 | `0x0D` Digitizer + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | 免切换输入法直打中英文与 Emoji（~184 字/秒） | `0x10` Unicode（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | Apple 脑机接口双向 UI 扫描反馈与索引点击 | `0x60` BCI（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS 实时通知/验证码/来电读取 + `0x10` 同芯片共存 | BLE ANCS + `0x10` Unicode | 已发布 |
| `ios-ble-hid-braille` | VoiceOver 盲文点显器反向读取屏幕状态 *(调研中)* | `0x41` Braille | 规划中 |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | 来电接听/挂断/静音与系统媒体控制矩阵 | `0x0B` Telephony + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |

*(说明：本仓库默认使用 **BLE HID** 无线传输，以释放 ESP32-S3 的 USB-C 口用于串口控制；但 USB-IF 标准 HID 触控屏描述符与传输层解耦，同样适用于 USB HID。)*

---

## 开源协议与商业授权

本项目采用 **[GNU AGPL-3.0-or-later](LICENSE)** 开源协议，同时提供**独立商业授权**：

- **开源使用（`AGPL-3.0-or-later`）**：允许个人学习、本地私有修改以及遵循 AGPL-3.0 协议的开源项目使用。若你对外分发修改后的固件，或基于修改版对外提供网络服务（AGPL 第 13 条），需按协议开放对应修改源码。仅通过标准 HID 协议与本固件通信的其他应用本身不构成 AGPL 衍生作品。
- **商业授权**：如需将本固件/代码集成到闭源硬件、专有固件或商业产品中且不愿受 AGPL-3.0 开源义务约束，请联系作者（`@chenshaorong0118`）获取商业许可。
