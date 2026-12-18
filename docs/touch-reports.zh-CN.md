# 外接 BLE HID（最高实测 12 指）与 CoreDevice 触屏报告对比

[English](touch-reports.md) · [5 指基础固件](../firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino#L47-L101) · [12 指压缩固件](../firmware/ios_ble_hid_multitouch_12/ios_ble_hid_multitouch_12.ino#L47-L107)

**本仓库现已通过 HID 描述符压缩，在免越狱 iPad mini（A17 Pro，iPadOS 27.3）上实测验证最高 12 个同时独立触点（0 丢包、未触顶）。** iPhone 17 Pro（iOS 27）目前实测至 5 指（尚未测试 6 指及以上）。由于我们在 12 指 3/3 全通后主动停止了探测，iOS / iPadOS 真正的系统触点硬上限尚未触及。

## 外接 BLE 触摸屏：如何突破 512 字节 Report Map 上限

BLE GATT 单个特征值（Report Map）长度上限为 **512 字节**。

- **未压缩 5 指基线**：[`ios_ble_hid_multitouch.ino`](../firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino) 中每组 Finger 重复声明全部 Global Items，**单槽占 57 字节**（负载 6 字节/指，5 指报告 31 字节）。仅 10 组就会膨胀到 570 字节，直接超过 512 B 上限。
- **Push / Pop 压缩方案**：在 12 组 Logical Collection 外层先统一声明公共 Global Items（`Usage Page=0x0D, LogMin=0, LogMax=1, ReportSize=1, ReportCount=1`），每组 Finger 内用 **`Push (0xA4)` / `Pop (0xB4)`** 恢复外层状态，并将 `X (0x30)` 与 `Y (0x31)` 合并为单条 `Report Count (2)` 的 `Input`。由此单槽描述符从 **57 B 压至 40 B**（含 7 位 `Tip Pressure 0x30` + 16 位坐标）或 **35 B**（7 位紧凑坐标）。

### 已在真机验证的压缩布局矩阵（iPad mini A17 Pro, iPadOS 27.3, BLE MTU = 517）

| 布局形态 | 触点数 | 单槽描述符 | 每指负载 | 单帧报告 | Report Map | 附带报告 | 真机实测结果 |
| :--- | :---: | :---: | :---: | :---: | :---: | :--- | :--- |
| 5 指基线（未压缩） | 5 | 57 B | 6 B（16 位 X/Y） | 31 B | 429 B *(含键盘/Unicode)* | Consumer / Kbd / Unicode | iPhone 5/5、iPad 2/2 实测通过 |
| 8 指压缩（`Pad8`） | **8** | 40 B | 6 B（Tip1+Force7, ID8, X16, Y16） | 49 B | **472 B** | Consumer + Kbd + Unicode | **6/6、7/7、8/8 全亮**，`fail=0`；实弹 95s 全曲 |
| 9 指压缩（`Pad9`） | **9** | 40 B | 6 B（同上） | 55 B | **512 B** | Consumer + Kbd + Unicode | **9 键基准 3/3 全命中、无残留**，`fail=0` |
| **12 指满精度（`MultiTouch12`）** | **12** | **40 B** | **6 B（0..10000 满精度 X/Y）** | **73 B** | **511 B** | **纯触控** | **9/10/11/12 指 3/3 全命中 + 7+4 叠加 11 指 3/3 全命中，`fail=0`** |
| **12 指紧凑型（`Stage12`）** | **12** | **35 B** | **4 B（0..127 7 位 X/Y）** | **49 B** | **501 B** | **Home (`0x0C`) + 1B 单键键盘 (`0x07`)** | **锁屏唤醒 → 解锁 → 完整演奏 → 锁屏实测通过** |

### 真机关键实测边界与发现

1. **12 指逐轮基准（`map=511, bytes=73, mtu=517, fail=0`）**：
   - 在横屏双排 GarageBand（Zoom 1×，关闭四指/五指多任务手势）下，通过逐键像素灰度差复算：**9 指 1/1、10 指 3/3、11 指 3/3、12 指 3/3 全部命中**（零漏键、零误触、抬手零残留）。
   - **保持 + 叠加按压验证**：先按住 7 键保持 400 ms，再叠加 4 键至 **11 指同时按住**（3 轮不同按序），3/3 全部 11 键命中且抬手干净；真实演奏《夜的第七章》全曲输出 11 指并发帧（定时延迟 `lag=0.22 ms`）。
2. **ATT MTU 守卫不可省**：当单帧报告达到 49–73 字节时，必须开启 `NimBLEDevice::setMTU(517)` 并在发送前检查 `len + 3 <= ble_att_mtu(connHandle)`，防止在低 MTU（如 23 B）下静默截断或丢包。
3. **修正 iPadOS 多指拦截边界（仅恰好 3 指）**：开启辅助功能「缩放 1×」后，iPadOS 拦截/延迟（~860 ms）的**只有「恰好 3 指」**（Zoom 三指手势）；**4 至 12 指全部正常直达前台 App**。当应用需要恰好 3 指同时触控时，在屏幕空白无害区补发第 4 个辅助触点即可完全绕过 Zoom 拦截。
4. **`Tip Pressure (0x30)` 实测结论**：利用原 7 位填充位上报 `0..127` 压力值时，iPadOS 完整解析不报错，但 GarageBand iPad 版忽略 HID 压力字段（其敲击力度由机身加速度计震动估算）。
5. **上限边界**：12 指测试通过后我们主动停止了实验（`probe22` 仅生成草稿脚本，未刷机/未实测）。已证实 iPadOS BLE HID `0x0D` 并非 5 指或 10 指硬上限，当前工程边界主要取决于 **512 B Report Map 编码密度、BLE ATT MTU 与前台 App 自身的多指上限**。

## CoreDevice 虚拟触摸屏

[公开描述符](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/Experiments/hid-descriptors/descriptors.txt#L1) 对应 UniversalHID 90.1 / CoreDevice 642.15。481 字节的 DigitizerReport 描述符定义了一份 464 位的输入报告。下表偏移从 0 开始，**包含 Report ID 9**，仅适用于该格式。

| 字节范围，含首尾 | 字段 |
| --- | --- |
| 0 | Report ID 9 |
| 1、2 | 触点计数和最大触点数，逻辑最大值均为 5 |
| 3–27 | 五组触点，每组 5 字节。每组含 5 位编号（逻辑范围 0–4）、3 个标志位和两个 16 位坐标 |
| 28–39 | 滚动字段 |
| 40–44 | 五个单字节厂商字段（0xFF1A / 0xE0F4） |
| 45–52 | 八个厂商字节（0xFF00 / 0x0102） |
| 53–57 | 滑动标志与填充位 |

描述符可确定字段宽度与位置。[字段分析](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/docs/protocol.md#L1119-L1166)和[抓包解码器](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/Experiments/devicehub-trace/decode.py#L85-L119)将两组厂商字段分别解释为各触点的身份值和小端远程时间戳。触点槽内的标准编号与这组厂商身份值应分开看。[公开单指抓包](https://github.com/ipbtools/ipb/blob/8c227a10710dad479852aa0203de729fed57471b/docs/protocol.md#L1218-L1249)中按下和抬起的计数均为 1，抬起时清除 Touch 和 InRange 位。单指记录无法证明接收端如何使用全部五个身份值。

## 离线复核描述符与字段边界

在仓库根目录使用 Node.js 18 或更高版本运行以下脚本。第一条命令会直接解析 [`ios_ble_hid_multitouch_12.ino`](../firmware/ios_ble_hid_multitouch_12/ios_ble_hid_multitouch_12.ino) 的 Push/Pop 压缩描述符（核验 `511 B <= 512 B`、栈平衡、12 个槽位位宽及 `73 B` 输入负载），并复核 CoreDevice 偏移边界；运行第二条前，将上面链接中的描述符纯文本保存为 `descriptors.txt`。

```sh
node tools/check-touch-layout.mjs
node tools/check-touch-layout.mjs descriptors.txt
```

## 真机验证建议

先按住两点，保持一点不动，抬起另一点并在新位置按下；随后扩展至 4–12 点并测试「保持 N 点 + 叠加 M 点」的并发按压。在 iPadOS 开启缩放 1× 时，注意避开“恰好 3 指”瞬态或记录其行为。记录同时触点峰值、保持中的触点编号是否连续、有无意外取消与抬手残留，并注明系统版本、机型、屏幕方向、多任务手势开关和缩放开关状态。仅凭 BLE 发送成功无法判断应用实际收到了几个触点。
