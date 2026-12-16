# UICore 保留；ChartCore 与 BridgeCore 退役条件

先解除依赖并验收，再退役本地或 GitHub 仓库。不改变现场服务，不覆盖历史标签。

## UICore（保留）

- 保留 UICore 仓库。它将承载共用 Web 组件、原生 HTTP/WS 入口和 API 适配；上下行协议由 UICore 映射到现有设备和任务接口，不把传输逻辑塞进采集与任务核心。
- 先以现有 Node.js 接口为兼容基准，保持页面路由、任务命令与回报、状态快照、谱帧和重连行为。原生入口通过同一套契约测试和板端切换验收后，才评估移除 Node.js 运行时和 Nginx；如 Nginx 还负责监听、静态资源或反代，先明确接替方。当前不选定新的 HTTP 库，也不改运行中的服务。
- 主仓已拆出无界面构建，旧 QML 源码及历史发布用途不因这个决定被删除。GitHub 主仓保留已有 UICore 依赖，暂不更新固定提交。

## ChartCore（先迁移再退役）

- 发布分支和本机主线不同。2026-12-16 核对 GitHub 主仓 master 为 `b6972cd`，`board/CMakeLists.txt` 仍从 ChartCore `bb67344` 将 `http/` 安装为 `http/charts/`；总控加载其中的谱图、趋势图、风羽和依赖资源。浏览器负责绘制，不代表构建不依赖 ChartCore。
- 把共享网页图表及第三方许可证迁入 UICore，保持已安装的 `http/charts/` 接口和 URL 不变。把采集、处理、落盘共用的风廓线数据类型移归 FamilyCore，不能用浏览器资源替代原生数据定义。
- 本地 UICore `1ef03f9` 收入 16 个与发布 ChartCore 对应 Git blob 一致的网页文件，路径为 `http/charts/`，Node 测试 6/6。FamilyCore `c4a0b19` 收回 `WindProfileFrame`；Windows Release FamilyCore 16/16、FamilyModels 1/1、TaskResidences `0211821` 3/3，主仓逐头编译和边界测试 1/1。用更新的 FamilyCore 时，主仓的原生边界测试和板端总控 CMake 不再取 ChartCore；老依赖固定值保留兼容支路。板端验证仅为 Windows 上生成 CMake，未编译 ARM64 程序。
- 以 GitHub `b6972cd` 的源码和实际固定的官邸源码离线试装：不提供 ChartCore 源目录，改从 UICore 装相同的 `http/charts/`，57 个安装路径及内容一致（Chart 文件的 Windows CRLF/LF 差异归一化后复核）；已通过总控的任务启停、重连和 V5 样本测试。用本地源码覆盖分别验证了两种 CMake 装配入口；这是离线试装，不是 GitHub 切换。经检验的 `chart-web-install.patch` 与退役备份一起保存，适用于含原板端安装入口的分支。
- 退役前，先对齐本地与 GitHub 主线、发布兼容的 UICore 与 FamilyCore 固定提交，并在计划交付的分支从空目录确认不拉 ChartCore。旧 QML 标签不改，保留恢复重建渠道。已校验含独立工作树引用的本地 bundle 与 GitHub 镜像，原 ChartCore 未删除。

## BridgeCore

- 当前板端 HTTP 总控在板端由原生进程管理 CDL5；温控使用独立板端入口，不需要为双雷达联合显示恢复底层桥接。2026-12-16 在本机用设备替身与留存 V5 谱帧复跑总控，设备状态、任务端口、重连和退出清理通过；不是实机或启动验收。
- 本地与 GitHub 主仓必须区别对待：较旧的记录曾保留 `laser-bridge`；GitHub `b6972cd` 已有原生 `lidar-laser` 和对应 HTTP 页。其 `board/workbench/boot/lidar-board-web.init` 仍会在启动时停止三套旧桥接，另外还使用旧部署位置的 CDL5 内核模块；旧 CDL5 回退脚本明确重启 `cdl5-bridge`。不应把原生替代源码存在误当成可以删除现场旧启动和回退产物。
- 替身离线通过激光 236 项应答与 49 项遥测检查，发布总控的激光替身已纳入迁移安装后的回归。不把这些结果当现场验收；须先核对板上实际版本、启动服务和 CDL5 回退，再从启动与回退链脱钩。未接触板卡，未删除 BridgeCore。
- 双雷达试验不等激光桥接退役：两块 Linux 板各自运行上位机并负责采集，Windows 临时程序先做两路只读状态和谱流汇总，明确来源、采集时刻和过期状态。不要把命令 WebSocket 当专用只读 API，不恢复双雷达现场联调。

## 2026-12-16 本地清理

- 主仓本地 master 已合并 GitHub 板端实施线和去 QML 主线，并在 `909b878` 合入 Web 启动、自包含模块路径以及 Web 回退说明。替身验证缺模块保护、DMA 已占用拒启、模块装载与 Web 就绪后启动 Nginx，打包回归及 Windows 原生边界测试通过。未重启或接触现场板子。需要使用匹配目标内核的模块和一个可回退的 Web 版本，并走 [板端启动与回退验收](../../board/workbench/boot/README.md)。
- BridgeCore 已移出活动工作区并删除 GitHub 仓库；CLI 复核为 404，旧本地仓库、GitHub 镜像、Git bundle 和原部署证据仍可恢复。现役板子的旧脚本、启动项和部署物未被修改。
- ChartCore 主检出已移出活动工作区，3 个关联工作树已修复并核对未改。UICore 的本地 `compat/chartcore-archive`（`a791fa5`）保留原 Git 提交，不进入 UICore 默认构建；用新克隆核对了正式 Windows 历史和直接官邸使用的旧固定值。遇到未改 URL 的正式旧标签，使用该归档检出原固定提交并传给 `FETCHCONTENT_SOURCE_DIR_LIDAR_CHARTCORE`，或只对单次执行的 Git 进程重定向旧 URL。不能用当前图表版本取代旧固定提交。
- ChartCore GitHub 仓库尚未删除。先发布 UICore 兼容归档分支、UICore 与 FamilyCore 的本次更新，以及已验证的主仓打包切换；默认仍走历史 QML 的官邸，应重定向其固定来源并验证、或明确列入归档恢复路径后，再删除远端 ChartCore。不强推，不改旧标签。

## 历史 QML 源码重建

历史标签和已发布安装包保持原样；现行交付是板端 Web 和原生构建，不需要 ChartCore 仓库。仍直接启用旧 QML 的历史工程，包括旧 TaskCore 固定值下的 Mczt、Hfnl、LidarQ、SimCard、SimGimbal、Sqaf 与三个独立任务源码，其默认旧下载地址不再是受支持的重建入口。需复现这些版本时，使用 [UICore 兼容归档](https://github.com/Lateef-ZHOU/UICore/tree/compat/chartcore-archive) 的准确旧提交，不使用归档分支尖端或 UICore master 替代该版本。

    git clone --single-branch --branch compat/chartcore-archive https://github.com/Lateef-ZHOU/UICore.git chart-compat
    git -C chart-compat checkout --detach <该版本固定的-ChartCore-完整提交>
    cmake -S <历史工程源码> -B <空构建目录> -DFETCHCONTENT_SOURCE_DIR_LIDAR_CHARTCORE=<chart-compat-绝对路径>

也可只对该次构建进程将旧 Git URL 映射到 UICore（不要写入全局 Git 配置），由历史 CMake 取回其固定 SHA。旧 TaskCore 的固定图表提交按任务/官邸分别为 `cd2f65f`、`3febdbe` 和 `903d72c`，使用对应源码文件声明的完整值。三套仍直接引用图表源码的官邸已改为从 UICore 拉取各自原 SHA，不需要此重定向。

## 2026-12-16 GitHub 发布与验收

- GitHub 主仓 `83fab19` 已切换，UICore `1ef03f9`、兼容归档 `a791fa5` 和 TaskCore `5839e4b` 均已发布。CDL5 `945cc7b`、镭晟 `b578420`、业贤 `ee8696d` 只改兼容来源 URL，保留各自原有固定提交；三个 QML 入口均从空目录配置成功。
- 从 GitHub 干净克隆主仓，使用空 CMake 构建目录并禁止访问旧 ChartCore URL；Git 日志无旧仓拉取。Windows Release 编译和 Core 测试 1/1，板端 Web 打包、替身设备任务/重连/V5 谱帧回归、Web 启动替身测试通过。公开归档检验了九个原提交；另用该归档方式验证了铭辰历史 QML 配置。
- 验收后删除 GitHub ChartCore，接口复核为 404；UICore 主线和归档分支仍可访问。未改旧标签，未部署或操作板端；实机更换启动脚本仍需验证目标内核模块、启动顺序和 Web 回退。
