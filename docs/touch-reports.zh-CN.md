# 两种 HID 触屏报告中的五个触点

[English](touch-reports.md) · [示例固件](../firmware/ios_ble_hid_multitouch/ios_ble_hid_multitouch.ino#L47-L101)

**本仓库的 BLE 固件已验证五指同时触控。** 另一种虚拟触摸屏也声明了五个触点。两者的描述符不同，现有证据无法确定 iOS 或 iPadOS 的全局触点上限。

## 外接 BLE 触摸屏

固件定义了五组 Finger。每组占六字节，包含触碰标志和填充位、触点编号、X 和 Y 坐标。末尾另有一个共用的触点计数字节。Report ID 1 对应的 BLE 特征值共 31 字节。现有测试开启了辅助功能里的「缩放」，倍率保持在 1×。看到双指捏合动作，无法据此判断系统缩放开关的状态。

扩展触点数需要同步调整描述符的 Finger 组数和固件限制。每增加一组，**描述符增加 57 字节，输入数据增加 6 字节**。仅十组 Finger 就需要 570 字节，超过本示例的 512 字节报告映射检查。测试十指需要调整编码。六指及以上尚未验证。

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

## 离线复核字段边界

从偏移 44 写入六字节会覆盖 44–49，改写第五个身份字节，同时只写到时间戳的前五个字节。可以确定写入范围与上述布局不符，实际对事件交付的影响仍待实测。

在仓库根目录使用 Node.js 18 或更高版本运行。第一条命令只使用合成标记。运行第二条前，请将上面链接中的描述符纯文本保存为 `descriptors.txt`。脚本读取本地文件，核对这一特定版本的描述符。

```sh
node tools/check-touch-layout.mjs
node tools/check-touch-layout.mjs descriptors.txt
```

## 真机验证建议

先按住两点，保持一点不动，抬起另一点并在新位置按下。再用五点重复，换指期间保持四点不动。记录同时触点峰值、保持中的触点编号是否连续、有无意外取消。对照发送帧与接收应用实际收到的事件。两种输入路径分别建立基线，注明系统版本、屏幕方向和缩放开关状态。仅凭发送成功无法判断应用收到了几个触点。
