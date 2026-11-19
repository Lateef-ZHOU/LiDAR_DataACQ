> **底层库已冻结（2026-11-18 用户定）**：HandleCore、DeviceCore 修改须先读各仓 AGENTS.md 并运行 Git 公共目录内可信冻结检查器；生产改动须限定解冻、验证、复审和再次冻结。不得绕到依赖副本修改。测试可补强，暂缓项保持；细则见协作约束。

# LiDAR_DataACQ：维护入口

本文件只放**现状快照**和**长期规则**，供新会话自动读取，须保持在 100 行以内。带日期的裁定流水与验证证据写入 [维护操作](docs/maintenance/validation.md)，用户可见的版本变化写入 CHANGELOG。当前进度和剩余事项见 [current](docs/tasks/current.md)，每阶段工作完成后更新。`docs/archive/` 下的归档文件默认不读，仅在追溯时查阅。

## 开始工作

1. 核对当前分支、未提交修改、最近提交，相邻依赖仓库同样核对；快照以 Git 为准。
2. 读本页现状与规则，再按"按任务阅读"打开相关文件，不默认遍历历史。
3. 区分三类信息：**用户已定**是约束，**代码现状**是可验证事实，**待定**不能擅自落实。
4. 当前用户指示优先。代码与旧裁定冲突时记录差异、核查依据；代码存在本身不等于用户批准。

## 现状快照（2026-11-19）

**版本与发布**
- master 最近发布为 Windows Release 2.4.0（2026-11-10），四设备三任务，18 项自有依赖从 GitHub 固定构建；说明见 [docs/windows-release.md](docs/windows-release.md)。
- 版本号只写在 CMakeLists.txt 的 `project(VERSION)`；规则见 CHANGELOG 开头。
- 2.4.0 后的本地未发布改动（族数据算法移入 FamilyCore、静态帧、GMB span 等）见各仓 README 和维护操作；远端固定提交未更新。

**装配**（`include/Workbench.qml`，`include/` 只有工作台启动与静态装配）
- 设备页：铭辰转台 `McztModule`、CDL5 10 kHz `Cdl5Module`、温控网口 `Tcm232UdpModule`、激光网口 `LaserUdpModule`。
- 任务页：单轴 `FixedTaskModule`、环形四轴 `CycleTaskModule`、蛇形四轴 `SnakeTaskModule`；三个任务只登记铭辰（GMB）与 CDL5（DAQ）族引用。
- 其他官邸库保留并链接，但不实例化；恢复时只在 Workbench.qml 重新声明并接回名单。
- 网口端点：Windows 192.168.100.200 ↔ 板端 192.168.100.100；CDL5 UDP 55200、激光 55100、温控 55300。界面只选网卡，不要求给系统网卡配置这些 IP；对端 MAC 由 ARP 学习。

**依赖与构建入口**
- TaskCore 本地更名 FamilyCore，DeviceCoro.h 下移 DeviceCore；本地构建使用 FETCHCONTENT_SOURCE_DIR_LIDAR_FAMILYCORE。GitHub 改名与固定提交更新待发布。
- 版本入口：`cmake/HandleDependency.cmake`、`ModuleDependencies.cmake`、`ResidenceDependencies.cmake`；清单和职责见 [modules/README.md](modules/README.md)。
- 原 `build/` 已清除全部相邻源码覆盖，18 项按 GitHub 地址和完整提交固定检出。运行 `build/run_LiDAR_DataACQ.cmd`，仍原地更新这一入口。

**CDL5 与板卡**
- cdl5Device 只有一种规格：ADC0 的 6/15/30 m 三路各 240 门 × 240 频点，九张图按门宽命名。功率谱按真实斜距与频率标注，径向风速/CNR 用各路斜距；零风速参考为型号常量 80 MHz。细节见 [CDL5 三门宽核查](docs/maintenance/cdl5-adc0-multires-review.md)。
- 板端 PS 维护源码在 cdl5Device 本地分支 `codex/board-ps-local`，公开分支不含。
- 未经用户明确授权，不操作板卡、FPGA、root 镜像、eMMC，不发出光命令。

**未完成事项**：见 [待办](docs/maintenance/backlog.md)。用户问"下一步"时读它。

## 架构要点

- 分层：Handle（传输与协议，HandleCore）→ Device（锁、运行槽、看门狗，DeviceCore）→ 设备族 GMB/DAQ（FamilyCore）→ 具体官邸（各设备仓库）；任务以协程编排。UICore 管公共界面，ChartCore 管绘图。Algorithm 仅提供通用矩阵、旋转、拟合、数组、墙钟历史与对象约束；LidarForward 归 SimCardDevice。
- `Lidar::FamilyModels` 是 FamilyCore 内 `models/` 的轻量入口，只传递 Algorithm；完整 `Lidar::FamilyCore` 入口再引入 DeviceCore、Qt Core 和 OpenMP。两个入口须固定同一版本。
- 唯一 QObject 来自 Handle；Device 继承具体 Handle 与纯 C++ DeviceBase，直接实现 `onData`。官邸 QML 页通过 attached 属性唯一创建并拥有 final 后端。
- 云台族：末端官邸直接继承 `GMBDevice<HandleT, CollectorT>`，协程按束保存 `GMBParameters`（目标、停稳、两轴速度），官邸 `paramsFor` 是造出参数的唯一入口。收集器归官邸，族层只保留公共到位/驻留判据。
- 采集卡族：无处理线程，官邸 Collector 持有原始帧缓冲与凑帧状态，族层只认 `assemble(字节, 时刻)`。功率谱、径向风和 CNR 通过只读共享份额交付。
- 连接阶段统一为 `ResourcePhase`：主动 close 在所属线程促断前同步发 `AboutToRelease`；`Acquired`/`Released` 只用于回读事实。
- 末端析构首句执行私有 `PreDestruction`：先停访问源并等待，再清本层状态，最后接续父层。
- 一次采集 = 一只 Collector；运行槽单槽 CAS 决定交付权。普通取消保留已完成帧；退出只保证生命周期安全，不排空保存。
- 详细契约见 [协作与设计约束](docs/maintenance/working-agreements.md) 和 [技术说明](docs/maintenance/project-context.md)。

## 按任务阅读

| 任务 | 先读 |
|---|---|
| 改任何代码 | [协作与设计约束](docs/maintenance/working-agreements.md)，再读相关仓库的 AGENTS/README 与源码 |
| 设备、任务、线程、生命周期 | [技术说明](docs/maintenance/project-context.md)的"设备与任务" |
| 云台角度、坐标换算、反演 | 技术说明的"坐标与数据" |
| 图表、缩放、主题、QML | 技术说明的"显示层" |
| 数字样机 | 技术说明的"仿真链路"；对外交付另读 `docs/sim/` 两份说明 |
| 构建、验证、打包、汇报材料 | [维护操作](docs/maintenance/validation.md) |
| 模块边界、固定版本 | [模块说明](modules/README.md) |
| 3D 选型依据（历史） | [3D 选型历史](docs/maintenance/3d-selection-history.md)，不据此重开选型 |
| 当前进度与剩余事项 | [current](docs/tasks/current.md) |

## 长期规则

**沟通与裁定**
- 用中文沟通。已有"用户定"不自行推翻；确需改变，先解释具体原因并征得同意。缺少用户意图时直接问清，不猜测历史决定，也不回查旧聊天。
- 注释描述当前行为与理由，历史放提交说明；不写改名史，不留已废弃方案。

**提交与推送**
- 本机桌面环境在 master 工作，按仓库分别本地提交；**推送须有用户指示**。
- 提交说明用中文 `type(scope): 标题`，正文写改动、理由、实际验证；用户裁定的标题保留"（用户定）"。不得用"验证同上"暗示未执行的检查已执行。
- 库改动顺序：在对应仓库修改、验证、提交 → 经授权推送 → 主程序更新固定完整提交。本地联调用原 build 的源码覆盖；交付前清除覆盖并验证远端拉取。

**代码**
- 不用 `friend`；不为假想需求加抽象、公开接口、状态缓存或薄转发；可变数据通常私有，protected 数据原则上只放 const。
- 启用 `QT_NO_KEYWORDS`：写 `Q_EMIT / Q_SIGNALS / Q_SLOTS`。同模块 QML 不写 `import Lidar`。
- 不用防抖、延时或额外状态位掩盖机制错误；有业务含义的定时器（采样节拍、看门狗）正常保留。
- 失败在发现原因的那一层记录并返回，成功只由最终调用者记录。
- 满足要求时优先使用现成容器：环形缓冲用 Boost.CircularBuffer。
- 改完检查相关旧调用、旧注释、无调用者接口和构建入口，清掉本次残余；不借机做无关的全仓整理。

**文档**
- 新决定写进对应说明；带日期的验证写维护操作或各仓 VALIDATION。
- 用户搁置或"先记着"的事立即写入待办；完成后移入完成记录并写依据。
- 本页只同步现状快照，不追加流水；超过 100 行时先精简。
- 每阶段工作完成后更新 `docs/tasks/current.md`。
- 汇报材料用单文件 HTML，面向非软件背景老师，讲可感知变化；规则与产物位置见维护操作。

## 验证

- 小改：增量构建原 build 后跑 8 秒离屏冒烟并比对 stderr 基线。
- 其他改动：四件套——Release 整编、单头自足、qmllint、离屏冒烟；涉及官邸 QML 时另跑 `all_qmllint`；改库时在该仓独立构建并跑 CTest。
- 命令与工具：见维护操作"日常验证范围"。CMake 在 `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`；git 在 `C:\Program Files\Git`；验证工具在 `C:/Users/lateef_zhou/.codex/lidar-tools/`。
- 已知基线：Release 整编零警告；各带 QML 的仓库对 `.rcc/qmlcache/` 生成文件局部豁免 C4702。冒烟 stderr 仅 Qt 字体目录提示。
- 记录本轮实际执行的范围，不借用历史通过结果；未连实物不得声称硬件已验证。

## 文件保存边界

日常工作只需要本仓库、`C:/Users/lateef_zhou/GithubRepo/` 下的相邻依赖仓库，以及 `C:/Users/lateef_zhou/.codex/lidar-tools/` 的已核查工具。验证记录和少量项目素材放 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/`。新会话依据维护文件、源码和 Git 提交工作，不读取旧助手笔记或聊天。
