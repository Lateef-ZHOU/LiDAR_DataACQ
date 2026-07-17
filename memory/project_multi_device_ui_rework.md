---
name: project-multi-device-ui-rework
description: 下一大轮=多云台多采集卡 UI 重做 + 云台采集卡绑定 + 多卡协程扇出/join；本轮为其扫清的单设备 UI 残留清单
metadata:
  type: project
---

2026-07-17 用户定调下一大轮方向（"这个版本是**多云台多采集卡**的"）。当前设备栈已支持多实例
（RUNManager 是装配根，平行加一台 LidarQDevice/第二台 SqafDevice 即可），但 **UI 与采集协程还是
单设备形状**，是下一大轮的主战场。

## 三件明确的未来工作（用户原话）

1. **多设备多页面 UI**："之后的 UI 肯定是多设备多页面的"——每台云台/采集卡各自的配置页与图组，
   而非现在的单 DAQDock/GMBDock + 单中央六图。
2. **云台与采集卡绑定**："进行联合采集时，得支持云台和采集卡绑定，这个功能目前没有"——一次
   联合采集里哪台云台配哪台卡，需要一个绑定关系（现在 RUNManager 写死 ptz_/daq_ 一对一）。
3. **多卡协程扇出/join**："协程之后也要改……即**同时发送采集命令，然后挂起，等待两个采集卡都
   采集完了再恢复**"——现在 runAcqCoro 是 `co_await` 单台 DAQ 顺序等；要改成向 N 台卡同时
   `start`、再等 N 个恢复器全部回来才 resume（一个 join 语义的等待器，或 N 个 RunAwaiter 的
   `when_all`）。设备栈的 RunState/finishRun 已是 per-device 独立，天然支持并发多台，改的是
   协程编排这一层。

## 本轮（八/九裁）为它扫清的单设备 UI 残留

删的：
- AppWindow 六图显隐（connect + onDAQConnectionChanged + chartIdx_ + 构造期 setTabVisible(false)）
  ——"那台 DAQ 的连接态"单数概念在多卡下不成立；六图改常驻可见。
- DAQDock / GMBDock 的 connectionChanged 接线 + onConnectionChanged 槽 + modelIdx_ + 型号页显隐
  ——同上 + 撞 [[feedback-no-ui-gating]]（UI 不做交互门控）。
- DeviceCore::handle() 出借口（随上面接线消失而零消费者）。

**留下的 AppStatusBar 死成员（重做时一起裁，勿忘）**——本轮没擅自删，因为删状态栏 widget 是
可见布局改动且部分该"接回"而非"删掉"：
- `daqNetworkLabel_` / `ptzSerialLabel_`（"网络配置/串口配置：…"）：本轮驱动它们的 setDAQNetworkStatus /
  setGMBSerialStatus 已零调用——**永久卡在"未配置"**。多设备下应改成 per-device 或移除。
- `daqReceiveBar_`（"FFT ID:X 接收/丢失"逐帧反馈）：**本轮之前就已死**（DAQ 帧路早改走官邸 onRX →
  processor，setDAQReceiveStatus 全工程零调用）。**倾向"接回"而非删**——从 HfnlDevice::onRX 判齐处
  喂一条，是有用的逐帧健康指示。对仗 ptzReceiveBar_（setGMBReceiveStatus 仍活，SqafDevice 在喂）。
- 连带死的信号/槽：setDAQNetworkStatus·resetDAQNetworkStatus·setGMBSerialStatus·resetGMBSerialStatus
  ·setDAQReceiveStatus 及其 Slots + ctor 里的 connect / reset 调用。

活的 AppStatusBar 成员（勿动）：`ptzReceiveBar_`（GMB 实时角）、`messageBar_`（showMessage 全站在用）。

相关：设备栈本身已 per-device 就绪，见 [[feedback-device-feed-statemachine]]；协程编排在 RUNManager
的 runAcqCoro，绑定关系届时可能要一个新的"采集计划"结构（对仗现有 RunPlan 之于云台波束序列）。
