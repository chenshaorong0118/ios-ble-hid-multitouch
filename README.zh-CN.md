# ios-ble-hid-multitouch

[English](README.md) | [简体中文](README.zh-CN.md)

> **隶属于 `iHIDCore` 技术体系** — *Open-source HID capabilities for Apple devices.*

**基于 ESP32-S3 与标准 BLE HID（`Usage Page 0x0D`）实现免越狱 iOS / iPadOS 原生 1:1 绝对定位与最高 5 指多点触控（缩放 `pinch`、旋转 `rotate`、双指 3D 俯仰、5 指星爆/漩涡）—— 无需 AssistiveTouch 光标、零校准、内置 iPad 4 方向横竖屏映射（落点误差 ≤ 0.2 pt）、原生回主屏（~100 ms）。**

> 已在免越狱 **iPhone 17 Pro（iOS 27）** 与 **iPad mini（A17 Pro）** 上真机实测（仅需开启 **设置 › 辅助功能 › 缩放 = 开（1×）**，`NimBLE-Arduino 2.5.1`，`esp32:esp32 3.3.12`）。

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
| **本方案：HID 触控屏 Digitizer（`0x0D`）** | **原生 1:1 屏幕坐标（0..10000），零校准** | **最高 5 指同时 `UITouch` 触点** | **零辅助触控光标、零卡死，原生支持缩放 / 旋转 / 3D 俯仰 / 5 指手势** |

开启 **设置 › 辅助功能 › 缩放**（保持 **1×** 无需任何放大）后，iOS 会将标准 HID 触控屏描述符（`Usage Page 0x0D`, `Usage 0x04`）直接派发为原生多点 `UITouch` / `PointerEvent(pointerType: "touch")`。

---

## 底层原理解析（为什么只要开 1× 缩放就行？）

很多人第一次看到“开启缩放”会误以为是用放大镜去移动和点击——**完全不是！**

- **缩放（1×）只是开启系统路由的“门阀开关”**：默认情况下，iOS 会丢弃外部蓝牙/USB HID 触控屏（`Usage Page 0x0D, Usage 0x04`）发来的报告。但只要打开 **辅助功能 › 缩放**（倍率保持 **1×**，画面零放大、零视觉变化），iOS 的辅助触控事件路由管线会被激活，直接把外设发来的标准 HID 触控屏报告翻译为**真手指 `UITouch` 事件**派发给前台 App。
- **不需要“移动鼠标光标”——每一帧直接发送绝对坐标手指状态**：ESP32 每帧发一个 31 字节的 BLE HID 报告，内含最多 5 根手指的 `[TipSwitch(按下/抬起), ContactID(0..4), X(0..10000), Y(0..10000)] + ContactCount`：
  - **点击 & 激活输入框**：在目标输入框坐标 `(x, y)` 发 `Tip=1`（按下）→ 保持 ~45 ms → 在同一 `(x, y)` 发 `Tip=0`（抬起）→ 发 `ContactCount=0`。对 iOS 和 App 来说这等同于**真人手指点了一下输入框**，光标会立刻聚焦激活。
  - **滑动 / 拖动**：保持 `Tip=1`，每 ~12 ms 连续发送沿路径插值的 `(x, y)`，终点再原位发 `Tip=0` 抬起。
  - **多指手势（缩放 / 旋转 / 5 指）**：在同一帧 31 字节报告里同时填入 2–5 个 `ContactID` 的坐标轨迹即可。
- **聚焦后的文字输入**：本仓库专注**触控与聚焦（`0x0D`）**；点击激活输入框后，如需输入任意中英文与 Emoji，配合同家族兄弟库 **[`ios-ble-hid-unicode`](https://github.com/chenshaorong0118/ios-ble-hid-unicode)**（`Usage Page 0x10`）或标准 HID 键盘（`0x07`）即可完成全链路。

```mermaid
flowchart LR
    A["ESP32-S3<br/>BLE HID 触控屏 (0x0D)<br/>31 字节 5 指绝对坐标报告"] -->|"Tip=1 / (x,y) / ContactID"| B["iOS HID 事件管线<br/>(由 Zoom=1× 打开路由门阀)"]
    B -->|"原生 UITouch<br/>(无光标、无放大)"| C["前台 iOS App<br/>(点击 / 滑动 / 5指手势 / 激活输入框)"]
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

### 2. iPad mini（A17 Pro）双横屏实测

在左右两种横屏方向（`1133×744` 逻辑分辨率，`744×1133` 物理竖屏面板）下验证：
- **固定物理竖屏轴**：iPadOS 不会自动旋转 HID 触控屏坐标轴。应用以下 4 方向逆变换后，双横屏 4 角靶点落点误差均 **≤ 0.2 pt**：
  - `orient 0`（竖屏）：`(hx, hy) = (x, y)`
  - `orient 1`（右横屏，充电口在右）：`(hx, hy) = (10000 - y, x)`
  - `orient 2`（左横屏，充电口在左）：`(hx, hy) = (y, 10000 - x)`
  - `orient 3`（倒置竖屏）：`(hx, hy) = (10000 - x, 10000 - y)`
- **iPadOS 手势边界**：单指、双指手势（`tap`、`swipe`、`pinch`、`rotate`）与 `Consumer 0x0040` 回主屏完全正常；但 iPadOS 上 3 指及以上同时触控会被系统缩放/多任务手势拦截（iPhone 上 5 指全部直达 App）。

---

## 5 条关键工程避坑

1. **安全抬手语义（防止释放时跳向左上角）**：抬手时必须先在每个活跃触点的**最后 `(x, y)` 坐标**发送 `Tip Switch = 0`，等待 ~12 ms 后再发送 `Contact Count = 0` 空报告；直接归零清屏会导致 iOS 在抬手瞬间向 `(0, 0)` 误拉动。
2. **横屏 / iPadOS 必须做物理竖屏逆变换**：直接切换 `orient 0..3` 即可零校准适配所有屏幕方向。
3. **iOS 蓝牙 GATT Report Map 缓存**：开发阶段修改 HID 描述符后，必须发 GATT Service Changed 指示或在蓝牙设置里**忽略此设备后重新配对**，否则 iOS 会沿用旧缓存。
4. **免滑底部条原生回主屏**：附带 Report ID 2 Consumer Control `Menu (0x0040)`，任何屏幕方向下都能 ~100 ms 直返主屏。
5. **可与 `ios-ble-hid-unicode` 无缝合体**：5 指触控 + 标准键鼠/Consumer + 25 字节 Unicode（`0x10`）总描述符仅 **493 B ≤ 512 B** BLE GATT 上限。

---

## 快速复现（ESP32-S3）

### 环境要求
- ESP32-S3 开发板（实测：ESP32-S3-PICO-1，8 MB Flash / 8 MB OPI PSRAM）
- `arduino-cli` + `esp32:esp32`（`3.3.12`）+ `NimBLE-Arduino`（`2.5.1`）

### 编译与烧录

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_multitouch
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_multitouch
```

### 使用方法
1. 在 iPhone / iPad 开启 **设置 › 辅助功能 › 缩放 = 开**（缩放倍率保持 **1×** 即可，无需放大；可关闭 AssistiveTouch）。
2. 在 **设置 › 蓝牙** 中配对连接 **`iHIDCore-MultiTouch`**。
3. 打开 USB CDC 串口（`115200` 波特率），按行发送指令（坐标 `0..10000`）：
   - `tap 5000 5000` — 单击屏幕中心
   - `swipe 5000 7000 5000 3000 260 20` — 平滑竖向滑动
   - `pinch 5000 5000 900 2800 360` — 双指放大
   - `rotate 5000 5000 2000 0 120 420` — 双指旋转 +120°
   - `twodrag 5000 6000 5000 3500 1400 380` — 双指平行拖动（地图 3D 俯仰）
   - `starburst 5000 5000 600 3000 420` — 5 指星爆扩散
   - `swirl 5000 5000 2400 120 500` — 5 指漩涡旋转
   - `orient 1` — 切换为右横屏映射（`0..3`）
   - `home` — 原生回主屏（`Consumer 0x0040`）
   - `s` — 打印 BLE 状态、方向模式与发包统计

---

## 已知边界与合规说明

[触控报告布局与离线校验](docs/touch-reports.zh-CN.md) · BLE 已验证五指，实际触点上限待测。

- **辅助功能缩放依赖**：依赖 iOS **设置 › 辅助功能 › 缩放 = 开（1×）**，未来 iOS 系统升级可能调整缩放对 HID 触控屏报告的路由行为。
- **硬件标识与认证**：示例固件使用 `pid.codes` 预留的本地测试专用 PnP ID（`0x1209:0x0001`），仅限研发测试。商业产品上市分发前须申请独立合法 VID/PID，并按法规完成 Bluetooth SIG Qualification 与无线电认证。

---

## iHIDCore 技术矩阵

| 仓库 | 核心能力 | HID Usage Page / 传输 | 状态 |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5 指绝对多点触控 + 4 方向横竖屏映射 | `0x0D` Digitizer + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | 原生 UTF-16LE Unicode & Emoji 输入（~184 字/秒） | `0x10` Unicode（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | 苹果脑机接口双向 UI 扫描反馈与编号选控 | `0x60` BCI（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS 通知/验证码/来电客户端 + HID `0x10` 共存 | BLE ANCS + `0x10` Unicode | 已发布 |
| `ios-ble-hid-braille` | VoiceOver 盲文显示器输出解析 *(规划中)* | `0x41` Braille | 规划中 |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | 电话与 Consumer 系统快捷键实测矩阵 | `0x0B` Telephony + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |

*(本示例固件默认使用 **BLE HID** 无线直连以保留 USB-C 串口控制，其底层遵循标准 USB-IF HID Digitizer 规范，描述符本身同样兼容 USB HID 传输。)*

---

## 开源协议与商业授权

本项目基于 **[GNU AGPL-3.0-or-later](LICENSE)** 开源，并**单独提供商业授权**：

- **开源使用（`AGPL-3.0-or-later`）**：个人学习、私下修改自用以及兼容 AGPL-3.0 的开源项目可免费使用。若向他人分发修改后的固件，或依据 AGPL 第 13 条通过网络向用户提供修改版服务，须遵守相应的完整源码提供义务。仅通过标准 HID 协议与其他应用交互不会自动使外部程序成为 AGPL 衍生作品。
- **商业授权**：如需将本代码或固件集成至**闭源固件、商业硬件产品或专有 SDK/服务**中而不受 AGPL-3.0 开源义务约束，请联系作者（`@chenshaorong0118`）另行获取商业授权。
