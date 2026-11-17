> **底层库已冻结（2026-11-18 用户定）**：HandleCore、DeviceCore 修改须先读各仓 AGENTS.md 并运行 ci/check_freeze.py；生产改动须限定解冻、验证、复审和再次冻结。不得绕到依赖副本修改。测试可补强，暂缓项保持；细则见协作约束。

## 2026-11-17：PacketProtocol 接入与发送引用（用户定）

buildFilter 已移至 PcapInterfaces，PacketProtocol 接管生产解析/封装，旧 PcapProtocol 删除。TX 的 send/onTX/connSend 统一 const vector&；RX 仍用 span。Pcap 删除主体中转复制，ARP 补发复用局部 UDPHolder，连接创建补齐 RAII 交接；多余构造继承、默认析构及 IPv4 判断删除。PcapParams 的 host 已拆成 pcapDeviceName 与 hostMAC，显示元数据留在枚举边界，本机 MAC 参与默认比较。32 条 ARP 队列、原连接保活、重连和关闭链保持，不新增成员状态。严格地址/长度边界见 HandleCore/docs/reference.md，构建与验证见维护操作。相邻源码覆盖；不改远端锁、不推送、不更新板端。

# LiDAR_DataACQ：维护入口

本文件只放**现状快照**和**长期规则**，供新会话自动读取，须保持在 16 KB 以内。带日期的裁定流水与验证证据写入 [维护操作](docs/maintenance/validation.md)，用户可见的版本变化写入 CHANGELOG。2026-11-09 之前的旧入口全文保存在维护操作末尾的附录“维护入口历史停点”，只供追溯，不作为现行约束。

## 开始工作

1. 核对当前分支、未提交修改、最近提交，相邻依赖仓库同样核对；快照以 Git 为准。
2. 读本页现状与规则，再按“按任务阅读”打开相关文件，不默认遍历历史。
3. 区分三类信息：**用户已定**是约束，**代码现状**是可验证事实，**待定**不能擅自落实。
4. 当前用户指示优先。代码与旧裁定冲突时记录差异、核查依据；代码存在本身不等于用户批准。

## 2026-11-14：DAQ 静态帧接入

四类采集卡直接填写最终 Spectrum 数组，径向风/CNR 保留 Spec 和只读份额；动态轴状态及重复检查删除，绘图数值转换留在边界。四束历史、算法、保存格式和取消链保持。联调仍用本地源码覆盖，不更新远端固定提交、不推送；验证见维护操作。

径向风计算仅从 Spec 读取波长及零风速参考；径向风图直接按起点、步进和数量抽稀，无占位数组。采集保存线程仅持上下文、帧时刻、设备名及通道结果只读份额，不再持有 Collector；保存字段及顺序不变。

## 2026-11-14：族模型双入口收尾

FamilyCore 的轻量模型与完整入口已在配置及增量重配置时核对库源码一致性，拒绝不同源码混用；重复依赖准备已清理。UICore 依赖拆分暂缓，算法与传输不变。sim-surface 仅作历史原型，当前验证入口及本轮结果见维护操作。仅本地提交，尚未推送。

## 现状快照（2026-11-12）

**版本与发布**
- master 最近发布为 Windows Release 2.4.0（2026-11-10，移植测试版），四设备三任务，18 项自有依赖均从 GitHub 按完整提交固定构建；运行包、第三方源码和校验清单在 `dist/`。笔记本需自行安装 Npcap。说明见 [docs/windows-release.md](docs/windows-release.md)。
- 版本号只写在 CMakeLists.txt 的 `project(VERSION)`；规则见 CHANGELOG 开头。

- 2026-11-14 本地未发布：WindField.h 已删除；仿真真值、采样与绘图直接共享 VerticalWindProfileUnit<SimCardChannelSpec>，生成归仿真官邸、插值归算法层；原网格与数值行为保持。验证见维护操作当日条目。

- 2026-11-14 本地未发布：族数据与算法移入 FamilyCore/DAQFamily、GMBFamily；绘图库链接轻量 FamilyModels（独立 models/ 入口），不引入族运行层。Algorithm 仅保留通用数学/数组/历史，删除 Qt/OpenMP 构建依赖；LidarForward 属于 SimCardDevice。详情与验证见维护操作，联调仍用本地源码覆盖。

**装配**（`include/Workbench.qml`，`include/` 只有工作台启动与静态装配）
- 设备页：铭辰转台 `McztModule`、CDL5 10 kHz `Cdl5Module`、温控网口 `Tcm232UdpModule`、激光网口 `LaserUdpModule`。
- 任务页：单轴 `FixedTaskModule`、环形四轴 `CycleTaskModule`、蛇形四轴 `SnakeTaskModule`；三个任务只登记铭辰（GMB）与 CDL5（DAQ）族引用。
- 其他官邸库保留并链接，但不实例化；恢复时只在 Workbench.qml 重新声明并接回名单。
- 网口端点：Windows 192.168.100.200 ↔ 板端 192.168.100.100；CDL5 UDP 55200、激光 55100、温控 55300。界面只选网卡，不要求给系统网卡配置这些 IP；对端 MAC 由 ARP 学习。

**依赖与构建入口**
- 2026-11-14 本地未发布：TaskCore 本地更名 FamilyCore，DeviceCoro.h 下移 DeviceCore；本地构建使用 FETCHCONTENT_SOURCE_DIR_LIDAR_FAMILYCORE。GitHub 改名与固定提交更新待发布，远端地址暂沿用 TaskCore.git。
- 2026-11-13 本地未发布：Algorithm 已定义 ValueObject / StationaryObject 及复制/移动禁令宏；固定数据帧、旧 LinearArray/LinearArray2D、风场帧和墙钟历史禁止复制/移动。TaskCore、绘图库及各采集卡统一用只读共享数组份额交接，QML 保活同一帧；重建历史替换所有者指针。原 build 使用相邻源码覆盖验证，远端固定版本未更新；说明与验证见维护操作本日条目。
- 版本入口：`cmake/HandleDependency.cmake`、`ModuleDependencies.cmake`、`ResidenceDependencies.cmake`；清单和职责见 [modules/README.md](modules/README.md)。
- 原 `build/` 于 2026-11-12 清除全部自有依赖的相邻源码覆盖，18 项按 GitHub 地址和完整提交固定检出；保留本机 Boost 第三方缓存。DeviceCore `2686df4`、TaskCore `6433d81` 及必要的 Algorithm、官邸配套提交已推送，具体版本见模块清单。运行 `build/run_LiDAR_DataACQ.cmd`（指向 `build/Release/LiDAR_DataACQ.exe`），仍原地更新这一入口，不另建版本目录或启动脚本（2026-10-29 用户定）；本轮不发新 Release。
- 2.4.0 含 11-09 以来全部改造（DAQ 族去处理线程、参数请求、统一处理与 JSON 落盘、收包与解析分离、二维功率谱、FamilyBase、虚函数收包钩子等），相关 9 个依赖与主程序、simonly 已推送 master；发布构建 `build/r240` 无源码覆盖，18 项依赖远端拉取与声明一致。准确版本见 modules/README。

**CDL5 与板卡**
- cdl5Device 只有一种规格（2026-11-10 删除旧规格并拍平为 `Cdl5Device`/`Cdl5Module`/`Cdl5Collector`），对应已部署的 PL `0x26110401`（Profile 7、10 kHz）：ADC0 的 6/15/30 m 三路各 240 门 × 240 频点，九张图按门宽命名。功率谱按真实斜距与频率标注（频率暂按 (15+n)·500/512 MHz，半 bin 待确认，见待办），径向风速/CNR 用各路斜距，风廓线用各路换算高度；零风速参考为型号常量 80 MHz（cdl5Device 的 `Configuration.h`），三路共用，不再有 cdl5-wind.ini；累积 1–6 s。细节见 [CDL5 三门宽核查](docs/maintenance/cdl5-adc0-multires-review.md)。
- 板端 PS 维护源码在 cdl5Device 本地分支 `codex/board-ps-local`（`support/ps-service/README.md`），公开分支不含。板端桥接服务 cdl5/laser/tcm232 开机自启，由 BridgeCore 维护。
- 未经用户明确授权，不操作板卡、FPGA、root 镜像、eMMC，不发出光命令。

**未完成事项**：见 [待办](docs/maintenance/backlog.md)。用户问“下一步”时读它。

## 架构要点

- 分层：Handle（传输与协议，HandleCore）→ Device（锁、运行槽、看门狗，DeviceCore）→ 设备族 GMB/DAQ（FamilyCore）→ 具体官邸（各设备仓库）；任务以协程编排（DeviceCore 协程 + FamilyCore 参考业务 + 三个任务仓库）。UICore 管公共界面，ChartCore 管绘图；FamilyCore/DAQFamily 持有通道数据契约、径向风与风廓线算法，GMBFamily 持有转台模型与标定算法。Algorithm 仅提供通用矩阵、旋转、拟合、数组、墙钟历史与对象约束；LidarForward 归 SimCardDevice。
- `Lidar::FamilyModels` 是 FamilyCore 仓库内 `models/` 的轻量头文件目标，只传递 Algorithm，供 ChartCore 读取族数据契约和模型，不加载族运行层、Qt 或 OpenMP。完整 `Lidar::FamilyCore` 入口再引入 DeviceCore、Qt Core 和 OpenMP；两个入口须固定同一版本，并检查源码一致性。UICore 的现有依赖保持。
- 唯一 QObject 来自 Handle；Device 继承具体 Handle 与纯 C++ DeviceBase，直接实现 `onData`。官邸 QML 页通过 attached 属性唯一创建并拥有 final 后端；不设中央工厂或 Hub。
- 云台族（2026-11-09）：末端官邸直接继承 `GMBDevice<HandleT, CollectorT>`，后者经 `FamilyDevice` 同时继承 Device 与纯 C++ 的 `GMBFamily`（不得继承 QObject；族基继承 `FamilyBase<Request, CollectorBase>`，2026-11-10）；QML 中云台以 QtObject 持有，C++ 收 QObject* 交叉转换验族。协程按束保存 `GMBParameters`（目标、停稳、速度），官邸 `paramsFor` 是造出参数的唯一入口（以 *this 出示通行证，2026-11-11），族口 `begin` 将请求交给 Device::start，由 Device 以参数构造 Collector。采集卡族同样直接继承（2026-11-09 第一步）：无处理线程，官邸 Collector 自己持有原始帧缓冲与凑帧状态，族层只认 `assemble(字节, 时刻)`：未凑齐返回空，凑齐那一口解析出通道（构造即算径向风/CNR），settled 当且仅当已返回通道（2026-11-10），族层在主线程发显示信号、提交独立线程保存并反演风廓线；功率谱、径向风和 CNR 分别通过 `shared_ptr<const Spectrum<Spec>>`、`shared_ptr<const RadialWind<Spec>>` 和 `shared_ptr<const CNR<Spec>>` 保留静态规格，`channelsReady` 共享通道元组交给各型号 Qt 绘图入口；风廓线直接传递 `shared_ptr<const VerticalWindProfileUnit<Spec>>`，类型定义归 FamilyCore/DAQFamily，按规格和高度角换算高度，不再用 LinearArray 表达整帧风廓线；请求为按值参数 `DAQParameters`（累积时间、朝向、落盘根、会话、同步位，2026-11-10 并入原 DAQContext），同样只能由官邸 `paramsFor` 造出（越界拒绝），型号收集器以参数公开构造。
- 连接阶段统一为 `ResourcePhase`：主动 close 在所属线程促断前同步发 `AboutToRelease`，供收尾发送、撤单、释锁（激光关光也挂在这里）；`Acquired`/`Released` 只用于回读事实，自动重连不发 `AboutToRelease`。
- 末端析构首句执行私有 `PreDestruction`（安全版析构）：先停访问源并等待，再清本层状态，最后接续父层。
- 一次采集 = 一只 Collector；运行槽单槽 CAS 决定交付权；完成帧在主线程先提交 onConsume，再通知等待器。普通取消保留已完成帧；退出只保证生命周期安全，不排空保存。
- 详细契约与历次裁定见 [协作与设计约束](docs/maintenance/working-agreements.md) 和 [技术说明](docs/maintenance/project-context.md)。

## 按任务阅读

| 任务 | 先读 |
|---|---|
| 改任何代码 | [协作与设计约束](docs/maintenance/working-agreements.md)，再读相关仓库的 AGENTS/README 与源码 |
| 设备、任务、线程、生命周期 | [技术说明](docs/maintenance/project-context.md)的“设备与任务” |
| 云台角度、坐标换算、反演 | 技术说明的“坐标与数据” |
| 图表、缩放、主题、QML | 技术说明的“显示层” |
| 数字样机 | 技术说明的“仿真链路”；对外交付另读 `docs/sim/` 两份说明 |
| 构建、验证、打包、汇报材料 | [维护操作](docs/maintenance/validation.md) |
| 模块边界、固定版本 | [模块说明](modules/README.md) |
| 3D 选型依据（历史） | [共享绘图库](prototypes/rhi-spectrum/README.md)；旧依据见 docs/maintenance 下三份 3d-* 文档，不据此重开选型 |
| 上下文迁移边界 | [迁移覆盖记录](docs/maintenance/context-sources.md)、[迁移核查](docs/maintenance/context-migration.md) |

## 长期规则

**沟通与裁定**
- 用中文沟通。已有“用户定”不自行推翻；确需改变，先解释具体原因并征得同意。缺少用户意图时直接问清，不猜测历史决定，也不回查旧聊天。
- 注释描述当前行为与理由，历史放提交说明；不写改名史，不留已废弃方案。

**提交与推送**
- 本机桌面环境在 master 工作，按仓库分别本地提交；**推送须有用户指示**。云端环境另按其约定。
- 提交说明用中文 `type(scope): 标题`，正文写改动、理由、实际验证；用户裁定的标题保留“（用户定）”。不得用“验证同上”暗示未执行的检查已执行。
- 库改动顺序：在对应仓库修改、验证、提交 → 经授权推送 → 主程序更新固定完整提交。本地联调用原 build 的源码覆盖；交付前清除覆盖并验证远端拉取。

**代码**
- 不用 `friend`；不为假想需求加抽象、公开接口、状态缓存或薄转发；可变数据通常私有，protected 数据原则上只放 const。
- 启用 `QT_NO_KEYWORDS`：写 `Q_EMIT / Q_SIGNALS / Q_SLOTS`。同模块 QML 不写 `import Lidar`。
- 不用防抖、延时或额外状态位掩盖机制错误；有业务含义的定时器（采样节拍、看门狗）正常保留。
- 失败在发现原因的那一层记录并返回，成功只由最终调用者记录。
- 满足要求时优先使用现成容器：环形缓冲用 Boost.CircularBuffer（2026-10-28 激光仓库裁定，2026-11-09 HandleCore 待发报文沿用）。
- 改完检查相关旧调用、旧注释、无调用者接口和构建入口，清掉本次残余；不借机做无关的全仓整理。

**文档**
- 新决定写进对应说明（协作约束、技术说明、各仓 README/AGENTS）；带日期的验证写维护操作或各仓 VALIDATION。
- 用户搁置或“先记着”的事立即写入待办，含日期、意图、现状和待定点；完成后移入待办的完成记录并写依据。
- 本页只同步现状快照，不追加流水；超过 16 KB 时先精简。
- 汇报材料用单文件 HTML，面向非软件背景老师，讲可感知变化；规则与产物位置见维护操作。

## 验证

- 小改（命令改名、QML 接线、薄转发整理）：增量构建原 build 后跑 8 秒离屏冒烟并比对 stderr 基线。
- 其他改动：四件套——Release 整编、单头自足、qmllint、离屏冒烟；涉及官邸 QML 时另跑 `all_qmllint`；改库时在该仓独立构建并跑 CTest。专项按风险选择。
- 命令与工具：见维护操作“日常验证范围”。CMake 在 `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`；git 在 `C:\Program Files\Git`；验证工具在 `C:/Users/lateef_zhou/.codex/lidar-tools/`（hc、lint、smoke）。
- 已知基线：Release 整编零警告；各带 QML 的仓库都对 `.rcc/qmlcache/` 生成文件局部豁免 C4702（Qt 头在优化阶段报，`/external:W0` 管不到），新仓库照此写。冒烟 stderr 仅 Qt 字体目录提示，与 `smoke/base_err.txt` 一致。
- 记录本轮实际执行的范围，不借用历史通过结果；未连实物不得声称硬件已验证。

## 文件保存边界

日常工作只需要本仓库、`C:/Users/lateef_zhou/GithubRepo/` 下的相邻依赖仓库，以及 `C:/Users/lateef_zhou/.codex/lidar-tools/` 的已核查工具。验证记录和少量项目素材放 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/`，不含旧聊天库。新会话依据维护文件、源码和 Git 提交工作，不读取旧助手笔记或聊天；未决技术事实用当前源码或官方资料核实。
