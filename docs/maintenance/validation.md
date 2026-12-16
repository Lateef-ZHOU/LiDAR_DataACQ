# 维护操作

## 主仓 QML 退役

- 在隔离工作树从 `bdd8771` 验证。Windows x64 Release 编译主仓无界面核心与公共头，`core_boundary` 通过（1/1）。ChartCore 只取固定版本的数据结构头文件，不执行其构建。
- 用本次工作树运行 `node board/workbench/tests/lifecycle.mjs ASSETS_ROOT`，Node 24.22.3、ws 8.23.1。回环测试通过：替身设备连接、任务独立端口、重连状态、录制 V5 原谱及任务销毁。板端源码与基线一致。
- 未重建 Linux ARM64 板端原生产物；未启动、连接或部署实板，也未改动正式发布或标签。保留历史混合设备测试源码；其 QML 构建入口停用。


带日期的验证证据按时间倒序排列。2026-11-17 之前的完整原文见 [归档](../archive/validation-2026-11-19.md)。当前进度见 [current](../tasks/current.md)。

## 2026-12-10 总控环形四轴首轮实测（用户定）

.174 只连接铭辰与 CDL5。用户确认现场可动范围及回程后，任务按世界方位 180.03°、180.53°、181.03°、181.53°，共同高度 5.00° 启动一次，配置每束累积 1 秒、停稳 2 秒。预览机械角与批准目标一致，两台设备均由环形四轴任务占用。

抓包只记录第 1 束 180.03° 与第 2 束 180.53° 的定位报文。第 2 束途中水平回报最高 181.37°，比该束目标高 0.84°，回落至 180.95° 时触发验收脚本的异常停止分支。观测回报仍在已批准的总区间内。只收一帧完整谱，帧序 0，921,664 字节，累积 1 秒，实测世界角有效，`sync=false`。第 3、4 束与第 4 束回第 1 束未执行，第四束 `sync` 未验。异常收尾未留绘制证据，原谱未保存。

任务页只发一次 STOP，18 ms 后任务空闲、两台占用清空。销毁后端口 `35407` 关闭，断开后铭辰抓包接口及 CDL5 控制、DMA 句柄均释放。终态任务列表为空，温控全程离线。记录位于 .174 的 `work/cdl5-supervisor-cycle-live-20261210/`。

## 2026-12-10 总控单轴当前位置实板验收（用户定）

.174 只连接铭辰和 CDL5。按当前安装标定换算目标世界方位 180.03°、高度 5.00°，任务页预览与启动前的机械角回报按 0.01° 分辨率一致。任务启动一次，设置累积 1 秒、停稳 2 秒。抓包只记录一条同点定位报文，解码目标为水平 180.03°、俯仰 5.00°。启动至首帧停任务前的 32 条角度回报均为该值。安装标定未改动。

铭辰和 CDL5 均显示由「单轴采集」占用，任务由转台前往推进至采集中。启动后 3,414 ms 收到唯一完整谱帧，帧序 0，921,664 字节，四路 240 × 240，累积 1 秒，实测世界角有效，`sync=false`。首帧与任务页唯一 STOP 在同一毫秒记录，26 ms 后任务回到空闲，两台设备的任务占用清空。Worker/WASM 处理同一帧，WebGL 实际绘制 3D 功率谱并截图，原谱未保存。

销毁任务后端口 `43667` 关闭。断开铭辰与 CDL5 后，抓包接口、`/dev/cdl5_dma_proxy`、`/dev/cdl5_ctrl` 均释放。温控全程离线，最终任务列表为空。记录位于 .174 的 `work/cdl5-supervisor-fixed-samepoint-20261210/`。

## 2026-12-10 修复后 CDL5 单卡实板复验（用户定）

.174 校验并原样运行 `4f2156c` 验收脚本。只连接 CDL5，浏览器只发一次 START，1,271 ms 后收到唯一完整谱帧。帧序为 0，CDSP v1 共 921,664 字节，包含 64 字节帧头和四路 240 × 240 原谱，累积时间为 1 秒。首帧后 1 ms 发出唯一 STOP，再过 12 ms 页面状态回到空闲。

Worker/WASM 和 WebGL 绘制记录对应同一会话的帧序 0，3D 功率谱截图在断开前保存。断开后 `/dev/cdl5_dma_proxy` 和 `/dev/cdl5_ctrl` 均无占用，温控、转台全程离线，任务列表为空。原谱未保存，未更改生产代码。留存证据位于 .174 的 `work/cdl5-supervisor-4f2156c-cdl5-single-20261210/`。

## 2026-12-10 板端总控 CDL5 单卡采集实测（用户定）

经 .174 从 `8780` 只连接 CDL5，从 `8769` 发出一次开始命令，累积时间为 1 秒且原谱不落盘。浏览器记录到同一会话的 CDSP v1 完整帧 `0–4`，每帧 921,664 字节，含 64 字节帧头及四路 240 × 240 原谱。WebGL 与 Worker/WASM 就绪，留存记录中未取得绘制完成的证据。

验收脚本误拦首帧后发出的停止命令，采集因此续帧。首帧后约 13.8 秒通过现有控制接口补发停止，确认空闲后断开 CDL5。浏览器关闭到补停期间的续帧数未测量。控制和 DMA 句柄均释放，三台设备终态离线，任务列表为空。记录位于 .174 的 `work/cdl5-supervisor-ebaaf71-cdl5-single-20261210/`。

## 2026-12-10 转台接口名刷新单文件部署（用户定）

经 .174 将 `ebaaf71` 的 `gimbal.js` 替换到板卡正式目录，原文件 SHA256 为 `d95db948dcfd785e529be537fa7b5a2be65542ddf1115bff480c0295aef36de0`，新文件和 HTTP 响应均为 `088d70b63feba9b47f58675120c473d7d308bd636d6b28fd11b29dc81a1d31a6`。旧部署清单其余 46 项一致。先断开原有铭辰只读连接，确认三台离线、任务为空后，按原参数重启预读静态文件的共享 Web 服务。新 Node PID `17680`、业务 PID `17759`。

.174 从 `8780` 打开转台页，初始接口为空。点击连接后同一文档显示 `eth0`，导航及重开次数均为 0。连续实测两帧的水平角均为 180.03°、俯仰角均为 5.00°，板端时刻相隔 110 ms。断开铭辰后抓包句柄释放，三台均离线、任务列表为空。业务命令仅涉及铭辰连接和断开。验收记录和截图位于 .174 的 `work/cdl5-supervisor-ebaaf71-20261210/`。

## 2026-12-10 板端总控三设备连接与回读（用户定）

通过 .174 的 Edge 在 `c6c8f1e` 总控依次连接温控、转台、CDL5，再按同一顺序断开。完成整序复验的六条浏览器命令均为 `connect` 或 `disconnect`，总控和设备页的连接阶段同步。没有下发运动、采集或任务命令。

温控回读 `TCM232`、序列号 `232-1794-80D4`、22.97 °C、输出关闭和 0 rpm，断开后实时字段归空。转台两轴为 180.03°、5.00°，时间戳持续推进，断开后保留最后一帧角度并提示回报中断，观察 2.2 秒无新回报。CDL5 已连接时为空闲，打开控制及 DMA 句柄，收到 0 帧谱，断开后两个句柄均释放。终态三台均未连接、任务列表为空，原服务进程继续运行。

首轮先打开转台页再连接，回报中的接口为 `eth0`，页面接口字段未随状态消息更新。验收脚本因此提前断开转台。该显示缺陷单独记录，整序复验按连接状态与两轴回报验收。首轮和整序复验记录分别在 .174 的 `work/cdl5-supervisor-c6c8f1e-live-20261210/`、`work/cdl5-supervisor-c6c8f1e-ordered-20261210/`。

## 2026-12-10 独立设备端口版部署（用户定）

经 .174 将 `c6c8f1e` 切换到总控 `8780`。归档 SHA256 为 `ec9213e236cac9905e8a93eaca28996b19d75e23ed81ea5c6d5be4a78dce1afd`，板端 47 项校验通过，ARM64 业务二进制沿用原版。备用四端口验证通过后退出，正式 Node PID `16833`、业务 PID `16864` 留在运行。

.174 的 Edge 从总控点击三台设备入口，各打开独立新标签。CDL5 `8769`、业贤温控 `8770`、铭辰转台 `8771` 都返回 HTTP 200，设备页无跨设备切换栏。本次仅验页面和端口，浏览器转发的业务命令为 0，任务列表为空，三台设备在验收结束时均未连接。部署结果和截图位于 .174 的 `work/cdl5-supervisor-c6c8f1e-20261210/`。

## 2026-12-10 设备独立端口与浏览器标签页（用户定）

设备页删除页内切换栏。总控链接在浏览器新标签打开 CDL5 `8769`、温控 `8770`、转台 `8771`，每个监听端口只提供对应设备的页面和 WebSocket。Node 验证三个设备监听隔离、跨设备升级请求返回 404，以及任务独立端口和销毁回归。Edge 验证三个设备链接各开新标签、温控和转台无页内设备导航。独立温控和转台演示入口同样分端口验证。本次改动在本地测试，板端尚未切换。

## 2026-12-10 板端 Web 总控 8780 部署（用户定）

经 .174 将 `5c6199b` 的 ARM64 总控安装到 `/root/apps/lidar-workbench`，归档 SHA256 为 `bfe10740fbaf75e768251c92fe2dc34409aa0ef5fb81f6a7c87a91616041d2e0`，板端 47 项校验通过。预检确认旧 CDL5 空闲，`/dev/cdl5_ctrl` 与 `/dev/cdl5_dma_proxy` 接口就绪。先在 `18880`、`18770`、`18769` 核对设备跳转和空闲任务生命周期，任务端口 `43885` 已释放，备用进程已退出。

旧 `8769` 和 `8770` 服务退出后，总控以 Node PID `16344`、业务 PID `16375` 运行。Edge 验证正式 `8780` 和三个设备页，空闲任务端口 `41739`、`43347` 均在销毁后释放。三台设备在总控启动后均未连接，业务进程无 DMA、温控串口或转台抓包句柄。激光与桥接保持原实例。验收只做空闲任务和页面操作。回退沿用原 CDL5 init 服务与原温控、转台启动命令。结果和截图位于 .174 的 `work/cdl5-supervisor-8780-deploy-20261210/`。

## 2026-12-10 板端 Web 总控本地验证（用户定）

总控 `8780` 经 WebSocket 管理设备与任务。CDL5 图窗 `8769`、转台和温控图窗 `8770` 使用浏览器标签页。创建任务后分配独立端口，打开和关闭页面只改变订阅，销毁由板端结束原协程后释放任务端口。铭辰沿用 `McztDevice`，CDL5 用原 `Cdl5DmaHandle` 接入采集卡族，单卡和任务共享设备锁，完整原谱与任务时参进入现有 CDSP 和 Worker/WASM。

ARM64 Release 构建与 QEMU 验证通过。QEMU 创建和销毁了原单轴、环形四轴和蛇形四轴任务，核对四束预览，断开设备时拒绝启动，管道 EOF 后退出码为 0。Node 和 Edge 用设备、任务替身及一帧实采 V5 核对了连接、预览、独立任务端口、关页续跑、销毁后端口释放和原谱传递。Windows Release 三个任务插件与主程序重新构建，8 秒离屏启动通过，标准错误只有字体提示。ARM64 产物和日志在 `build/board-workbench-arm64/`，Edge 截图在 `build/board-workbench-web/`。本轮未切换板卡服务，也未运行实机四轴任务。

## 2026-12-10 铭辰沿用原链路接入板端 Web（用户定）

铭辰 `c2ed456` 将桌面 QML 注册放到独立头，板端使用 Qt Core 创建原 `McztDevice`，经原 `open()` 连接并订阅 `anglesReady` 中的水平和俯仰。ARM64 Release 构建、Windows Release 公开头和 `McztDevice_page`、Edge 双页预览均通过。Web 转台页只提供两轴回读。

经 .174 核对新包 32 项哈希。独立读角时，原 `PcapHandle` 用板卡 MAC 应答 ARP，收到 1,183 个转台 UDP 上报并解出 75 个角度样本。发往转台的 UDP 为 0，板卡地址与安装标定保持原样。实板 `8770/gimbal` 显示水平 180.03°、俯仰 5.00°，Edge 连续收到 5 个时间递增的样本。

切换 `8770` 时，温控用原采集程序和 `/dev/ttyUSB0` 重新连接，随后连续收到 5 个样本，温度、电流、电压三张趋势图正常。`8769` 的 CDL5、桥接实例和开机条目保持原状。抓包、截图和结果位于 .174 的 `work/mczt46-original-chain-20261210/`。

## 2026-12-10 铭辰转台 Web 只读候选

温控 Web 服务增加可选的铭辰转台页。ARM64 后端用 libpcap 被动接收，复用铭辰的帧校验和角度解码。回放核对了滤掉异源 UDP、错误校验和、截断包及 100 ms 以内的重复取样。机械角和配置安装标定后的世界角分别对齐预期值。Edge 验证双设备导航、300 点角度历史和连续更新，原温控三张趋势图仍可用。通过子进程回放验证双实测入口、未配置标定时世界角留空和断流状态。

实板预检通过 .174 对铭辰的 `192.168.6.6:2000 → 192.168.6.10:1000` 上报被动抓包 12 秒。板卡 `eth0` 和 .174 的有线、无线网卡均为 0 包。安装标定未核实。板卡的温控和 CDL5 服务继续运行，转台候选待收到实际回报后切换。构建产物和浏览器预览分别在 `build/board-gimbal-arm64/`、`build/board-gimbal-preview/`。

补查 ARP 时，板卡 `eth0` 收到 12 条、.174 有线网卡收到 17 条源为 `192.168.6.6` 的广播，目标查询 `192.168.6.10`。现有链路可见转台侧网络活动，采样窗口内没有 ARP 应答或角度 UDP 报文。部署包板端 32 项校验通过，候选在板端被动运行 5 秒交付 0 帧。温控 `8770` 和 CDL5 `8769` 仍由原进程运行。

## 2026-12-10 业贤温控板端只读部署

经 .174 将 `bdd4e54` 的 ARM64 部署包安装到板卡 `/root/apps/lidar-temperature`，Web 地址为 `http://192.168.1.11:8770/`。实测 USB 1.3 解析为 `/dev/ttyUSB0`，回读型号 TCM232、序列号 `232-1794-80D4`，由温控采集子进程独占串口。旧配置对应的 USB 1.2 未枚举。`tcm232-bridge` 已处于停止状态，保持停止。激光 Bridge 和 CDL5 Web `8769` 继续使用原进程，开机登记保持原样。

.174 的 Edge 确认温度、电流和电压三张曲线出图。独立 WebSocket 校验收到 5 个连续实机样本，间隔为 1 秒。现场读数为实际温度 23.89 °C、设定温度 28.00 °C、实际输出关闭、电流 −0.004 A、电压 0.37 V、风扇温度 20.01 °C、转速 0 rpm。验收记录和 Edge 截图位于 .174 的 `work/lidar-temperature-live-20261210/`。

## 2026-12-10 业贤温控 Web 只读预览

`board/temperature` 独立构建 ARM64 Release，复用温控 `52cff44` 的 `Tcm232Device` 和正式版的 HandleCore、DeviceCore、OthFamily 固定值。读数通过管道交给 Node，再由 `/temperature` WebSocket 推送。程序在板端每秒轮询，页面保留最近 300 个时间样本。

QEMU 串口替身验证收到 14 条状态和两组连续遥测，核对了型号、输出、风扇和四个趋势值，管道 EOF 后退出码为 0。用同一份记录走 Node 的子进程入口回放到 Edge，逐项回显正确。独立演示模式的三张图持续更新，页面刷新能恢复历史，浏览器页面错误为 0。构建产物和截图分别保留在 `build/board-temperature-arm64/` 和 `build/board-temperature-preview/`。现场温控未连接。

## 2026-12-10 板端 Web 移植的温控后端验证

以 3.3.2 的四设备三任务装配为移植目标。业贤温控在 ARM64 上复用 `Tcm232Device` 的串口后端。首次离线交叉构建发现旧独立固定依赖仍使用不同版本的串口模板和设备族接口。温控本地提交 `52cff44` 将独立构建的 HandleCore、DeviceCore 和 OthFamily 分别对齐到正式版的 `be2d310`、`373e384` 和 `eaf89bd`，删除 GCC 拒绝的冗余 `using Transport::send` 声明。实际命令继续调用原传输入口。

在 ArchHFNL 的 PetaLinux SDK 中用准确的固定源码构建 Release，开启串口和设备末端，关闭 QML。校验 `ObjectPolicy.h` 与固定 SHA256 一致。`serial_delivery` 为 AArch64 ELF，Qt 依赖仅为 Qt Core。QEMU 以 0 退出，覆盖温控成帧、发送队列、重连和完整设备回报。日志保留在温控仓库 `build/web-migration-arm64/`。Web 接线与真实温控读写待验。

Windows 用相邻源码覆盖构建 Release。无界面 `serial_delivery` 通过，用时 4.87 秒。完整 QML 构建通过，初测在异步串口尚未打开时注入数据而触发 `No fake serial input`。用例改为等连接成功后再注入，复测通过，用时 8.28 秒。Windows 日志保留在温控仓库 `build/web-migration-windows*-ctest.log`。

## 2026-12-13 四轴同步版本上板（用户定）

主程序将环形和蛇形任务固定到 `9c6fff4` 和 `e9c338a`，这两份提交保留了原有 HTTP 页面。主程序从 GitHub 固定提交重新装配 10 项 Web 依赖，Node 生命周期和 Edge 合成回放通过。环形连续七帧，两个页面从帧序 0 和 2 接入后分别得到 4 列和 2 列。蛇形往返七帧，两端各新增一列。四通道每列各 240 门。

ARM64 交叉构建先复现板上旧程序，再替换两个任务头文件构建新版。用上述远端检出的七份原生模块源码独立重建，结果与板上运行的 `lidar-workbench` 一致，SHA256 为 `55f16e16211c73bb7e62c881d6f407f25b4893fe703ca062d111911b8338c601`。板端临时启动仅创建三个空闲任务，输入结束后正常退出。Qt 报告将 C 区域设置切换为 C.UTF-8。

切换前后均为四台设备离线、三个任务空闲。仅替换业务程序和包内校验清单。55 份网页和服务文件与源码一致，清单中 17 项旧哈希据此更新，未替换页面。原参数重启 Web 服务后，包内 77 项校验通过。Edge 只读打开总控、环形任务页及四个设备页通过。SD 状态分区已备份旧程序和启动归档。新启动归档 152 项中只更新上述两个文件，公钥不变，归档 SHA256 校验和新建 SSH 连接通过。未重启板卡，未连接设备或执行实机任务。

## 2026-12-13 环形逐束同步与蛇形端点同步（用户定）

本地验证使用 CycleTask 44a80ef、SnakeTask fd81401、cdl5Device 15e80c2、HfnlDevice 5cec8f7、LidarQDevice d5ac1f3、SimCardDevice 9735367。任务启动时建立一次会话。环形每一束均为 `sync=true`，蛇形首束同步位为假，此后在两个端点置位。单轴同步位为假。Web 继续使用各窗口自己的四束缓存。桌面各采集官邸在会话变化时清空用于反演的输入。每列沿用最新一束帧时刻。

Windows 本地源码覆盖的设备生命周期 `task_sequences` 通过，覆盖双卡单轴 4 束、环形 9 束、蛇形 14 束、停止和重启。CDL5 Release、公开头和 CTest 4/4 通过，流水线核对第五束产生第二列，并核对重新启动后须收齐新四束。两个任务及国耀、国实和仿真采集卡的改动头文件单独编译通过。四路装配检出的 Release 主程序和 16 图页装配通过，主程序及两个任务的 qmllint 退出 0，8 秒离屏冒烟 stderr 与字体基线逐字节一致。CMake 配置提示缺 Qt6TaskTree 和未使用的 ObjectPolicy 覆盖变量。

Node 生命周期与 Edge 本机合成谱流通过。两页分别从帧序 0 和 2 开始接收，到帧序 6 时各有 4 列和 2 列。跳号、会话更换、缺姿态后都须重新取得连续四束有效输入。蛇形 ①②③④③②① 在第 4、7 帧各追加一列。环形留存和逐字节回放支持从非零帧序开始，旧版实采 0–3 帧目录通过读回和哈希校验。日志见 `build/ring-sequences/`。本轮为本机验证，板端业务程序待更新。

## 2026-12-12 官邸 HTTP 页面装配（用户定）

在 Windows 从十个官邸和公共模块目录配置并安装板端 HTTP。Node 通过同一安装目录启动，替身连接、任务绑定、预览、开始与结束、重连和 V5 转 CDSP 通过。Edge 从总控打开四个设备页和三个任务页，检查任务波束字段数量为 1、4、4，绑定在刷新后恢复。

CDL5 使用同一份实采谱离线回放四束。仅第四束带同步位，浏览器渲染一列风廓线，功率谱正常绘制。径向风横轴为 −90～90 m/s，CNR 横轴为 −50～50 dB，转台角度图纵轴为 0～360°。浏览器验收无脚本或资源错误。范围限于本地 HTTP 安装包和替身，QML 与板端本机业务程序未重编。

## 2026-12-08 Windows 3.3.2 UDP-only 正式发布（用户定）

注释标签 `v3.3.2` 指向构建提交 `9d687a654776f201c5ad22ef129b4e924af8f0e0`。干净目录按 13 项远端固定提交构建 Windows x64 Release。ChartCore 固定到 `d3d20ad`，实际编译的热图两轴桶宽下限为 4 个逻辑像素，缩放档位倍率为 4。

装配确认四设备、三任务和 12 个 CDL5 图页。新 exe 的版本资源为 3.3.2，离屏运行 8.015 秒，stderr 与 3.3.1 的对应基线逐字节一致。导入表和运行时加载模块均无 `libserialport.dll`。

运行 ZIP 的 exe 与构建产物哈希一致，307 份许可逐项匹配。解压后用干净 PATH 启动 8 秒通过，stderr 与上一版解压包一致。第三方源码与许可 ZIP 的 339 项哈希逐项通过。Release 说明采用 CHANGELOG 的 3.3.2 小节，三份附件的远端大小和 SHA256 均与本地一致。运行包已通过匿名访问检查。构建及核对记录见 `build/udp-only-3.3.2/`。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.3.2)

## 2026-12-08 Windows 3.3.1 UDP-only 正式发布（用户定）

注释标签 `v3.3.1` 指向构建提交 `7c97024fd9e84c70ea4058905488f27f8fc07d72`。独立干净检出按 13 项远端固定提交构建 Windows x64 Release，逐项核对来源和提交。五项更新为 ChartCore `fd89c01`、CDL5 `c7e38f9`、铭辰 `3ad2ac5`、温控 `cff5004`、镭晟 `5a142fa`。CDL5 的桌面改动接在远端板端更新 `5dc1f97` 之后。

装配探针确认四设备、三任务和 12 个 CDL5 图页。新 exe 版本为 3.3.1，离屏运行 8.009 秒，默认字体环境下 stderr 与 3.3.0 基线逐字节一致。导入表、运行时加载模块和运行包均无 `libserialport.dll`。

- 运行 ZIP 包含 3.3.1 exe 和 307 份许可，exe 与构建产物的 SHA256 一致。解压后用干净 PATH 启动 8 秒通过，stderr 与 3.3.0 解压包一致。
- 第三方源码与许可 ZIP 包含 339 项材料及内部 `SHA256SUMS.txt`，逐项哈希通过。外部 SHA256 清单列出两个 ZIP。
- Release 说明采用 CHANGELOG 的 3.3.1 小节。三份附件均已上传，远端大小和 SHA256 与本地一致。匿名请求确认 Release 已正式发布。

主程序和历史安装包仓库已设为公开。主程序、依赖、CDL5、BridgeCore 及配套仓库共 25 个，已核对可匿名访问。发行附件见 `dist/udp-only-3.3.1/`，构建和核对记录见 `build/udp-only-3.3.1/`。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.3.1)

## 2026-12-07 Windows 3.3.0 UDP-only 正式发布（用户定）

注释标签 `v3.3.0` 指向实际构建提交 `eb04a66f52c046fb52153e42fed9ae70a707ad6d`。在独立干净检出中按 13 项远端固定提交构建 Windows x64 Release，逐项核对提交和来源。FamilyCore 为 `eaf89bd`，ChartCore 为 `d01ca75`，CDL5 为以 `76e3884` 接入两笔绘图改动的 `8eb94ae`。编译与链接零警告。

3.3.0 新 exe 的装配探针退出码为 0，确认四设备、三任务和 12 个 CDL5 图页。程序离屏运行 8.010 秒，stderr 与发行构建基线逐字节一致。exe 导入表、启动时加载的模块和运行 ZIP 均无 `libserialport.dll`。

- `LiDAR_DataACQ-3.3.0-udp-only-win64.zip` 中的 3.3.0 exe 与已验证构建的 SHA256 一致，307 份许可逐项匹配。解压后用干净 PATH 启动 8 秒通过，额外 stderr 行数为 0。
- `LiDAR_DataACQ-3.3.0-udp-only-third-party-sources.zip` 内恰好为 339 项材料及内部 `SHA256SUMS.txt`，逐项校验通过。
- `LiDAR_DataACQ-3.3.0-udp-only-SHA256SUMS.txt` 记录两份 ZIP 的 SHA256，数值与实际文件一致。

GitHub Release 已正式发布，说明采用 `CHANGELOG` 的 3.3.0 小节。三份附件的远端大小及 SHA256 均与本地一致。构建、冒烟和远端核对记录见 `build/udp-only-3.3.0/`，发行附件见 `dist/udp-only-3.3.0/`。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.3.0)

## 2026-12-07 CDL5 动态镜面与四种谱源（用户定）

CDL5 右栏「绘图」分区提供镜面斜距和功率谱显示源。镜面初始值为 480 m，输入范围为 0 至 1,428 m，给 6 m 曲面至少保留两行。结束编辑即向三路应用新遮蔽，各路从达到输入斜距的第一门归零。可见曲面用已有帧立即重绘，隐藏曲面在切回时用缓存帧重绘。径向风和 CNR 从全帧重新取值，热图和风廓线沿用已有历史。

功率谱默认显示原始采集谱，可切换到均值、均值＋Hann 或均值＋高斯。三种平滑谱来自去本底后的拟合链，均从当前帧直接选取。15 m 混合图在 3,600 m 拼接分别处理完的 15 m 和 60 m 谱，近段取 240 门，远段取 180 门。

本地集成使用 FamilyCore `eaf89bd`、ChartCore `d01ca75` 和 CDL5 `c933472`。ChartCore 与 CDL5 的 Windows Release、公开头编译和 CTest 均通过，两套 CTest 各 4/4。ChartCore 首次并行运行的遥测拖动断言未通过，独立复跑和随后串行全套均通过。两项 QML 检查退出码均为 0，CDL5 有 6 条既有的设备类型提示，ChartCore 有 4 条 `setData` 类型提示。

离屏图页用一份已交付帧核对四种谱源切换，并核对镜面从 480 m 改到 450 m 后的三路斜距、径向风和 CNR、热图时间边界及风廓线遮蔽。热图用例验证解除遮蔽后可重画旧帧的近端门。四槽实采文件经 UDP 离线回放通过，输入 SHA256 为 `f4fa31e4554286f55f646926bdb47a319407ad854d53f9ff205421c26911ec74`。

主程序 Windows Release 构建通过，装配探针确认四设备三任务和 12 个 CDL5 图页。新生成的 3.2.1 exe 离屏运行 8.013 秒，stderr 与发行构建基线逐字节一致。集成产物及验证日志见 `build/cdl5-plot-controls/`，试用入口为 `main-clean/run_LiDAR_DataACQ.cmd`。

## 2026-12-07 CDL5 热图主程序集成验证（用户定）

在独立目录用主程序 `210c7db` 和更新后的装配探针做 Windows x64 Ninja Release 构建。CMake 本地覆盖使用 ChartCore `207741a` 和 CDL5 `0497ca6` 的源码归档。其余 11 项自有依赖复用已核验的 3.2.1 固定源码。编译与链接零警告。

`laser_assembly` 退出码为 0。探针核对四设备三任务、6 m、15 m 混合和 30 m 的 12 个图页，以及一份合成帧经新信号更新三张热图后的时间边界、静态遮蔽和末门终点。固定版走原信号和九页检查，已用 3.2.1 固定依赖的编译命令核对新探针可编译。CDL5 实际热图继续使用 Collector 的 `frameTime()` 和本帧 `accumSec`。

新生成的 3.2.1 exe 以干净 PATH 离屏运行 8.009 秒后结束检查。标准输出为空，标准错误与发行构建基线逐字节一致。导入表和运行时模块均无 `libserialport.dll`。依赖、构建、装配和启动记录位于 `build/cdl5-heatmap-integration/`。

## 2026-12-07 ChartCore 本地覆盖的主程序集成验证（用户定）

从主程序 `3354b95` 和 ChartCore `4b14eb6` 分别导出源码，在独立空目录完成 Windows x64 MSVC Release 构建。逐文件核对两份 Git 归档，确认编译使用本地 ChartCore 快照。13 项自有依赖中其余 12 项从 GitHub 拉取，完整提交号及远端均与 3.2.1 固定清单相符。

现有 `laser_assembly` 探针退出码为 0。确认默认四设备三任务、九个 CDL5 图页、15 m 混合通道接缝处的径向风和 CNR，以及风羽帧交付。数据由探针合成，设备保持断开。新生成的 3.2.1 exe 离屏存活检查为 8.011 秒，随后受控退出。标准输出为空，标准错误与发行构建基线逐字节一致。导入表和运行时模块均无 `libserialport.dll`。

源码核对、依赖清单、装配和启动记录位于 `build/chartcore-4b14eb6-integration/`。主程序的 ChartCore 固定值仍为 `b3e1f7f`。

## 2026-12-07 Windows 3.2.1 实机只读验收（用户定）

在 Windows 主机 `192.168.128.174` 上运行 3.2.1 正式运行包，使用有线「以太网」，每次只连接一台设备。

| 设备 | 结果 | 实机观察 |
| --- | --- | --- |
| 铭辰转台 MCZT46 | 只读通过 | 转台水平角 180.18°、俯仰角 5.00°，世界方位角 180.18°、世界高度角 5.00°。两次观察相隔约 13 秒，角度图持续追加新样本。 |
| 镭晟激光器 | 只读通过 | 回读型号 `1550-ACI-MP`、关光、外控，脉宽 800 ns、频率 10 kHz、功率 0.0%。两次观察相隔约 14 秒，温度、电流和电压趋势均持续更新。 |
| 业贤温控 TCM232 | 待核对 | 型号、实际温度、输出状态和风扇信息均未回读，温度、电流和电压趋势均无数据。 |

温控保持连接时，在有线网卡短时抓包，按 UDP 55300 筛选。约 4.3 秒内捕获 100 条出向记录（未去重），从 `192.168.100.200:55300` 发往 `192.168.100.100:55300`，载荷可见 `TC1:TCADJTEMP?`，未见反向 UDP 55300 回包。同网卡访问同一桥接地址的 UDP 55100 时，镭晟回读正常。已将证据交给另一个会话核对 UDP 55300 转发和温控串口回程。

温控在抓包结束后已断开。验收未发转台运动或激光出光指令，未改安装标定或设备设定，未保存采集数据或运行任务。CDL5 和 BridgeCore 未操作。

## 2026-12-07 Windows 3.2.1 本机启动入口切换（用户定）

本机 `build/run_LiDAR_DataACQ.cmd` 改为调用 `dist/udp-only-3.2.1/unpacked/LiDAR_DataACQ/启动.cmd`，删除原入口额外设置的 Qt 和 libserialport 路径。脚本按本机 OEM 936 保存。桌面快捷方式继续打开原 `build` 目录，CMake 的入口生成规则保持。

从本机入口实际启动，进程路径为 `dist/udp-only-3.2.1/unpacked/LiDAR_DataACQ/LiDAR_DataACQ.exe`，窗口标题为「LiDAR 数据采集系统 3.2.1」。前台截图确认四个设备页为铭辰转台、国实 CDL5、业贤温控和镭晟激光器，三个任务页为单轴采集、环形四轴和蛇形四轴。本次进程运行 8.027 秒后受控结束，启动脚本也已退出。未连接设备或启动任务。

## 2026-12-07 Windows 3.2.1 UDP-only 正式发布（用户定）

GitHub Release 已正式发布。注释标签 `v3.2.1` 指向 Windows Release 构建提交 `3354b95eb12c40f3d685a59e564c974c651eda84`，发布说明使用该提交的 CHANGELOG 3.2.1 小节。现有运行包、源码与许可包和外层清单直接上传。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.2.1)

| 附件 | GitHub SHA-256 核对 |
| --- | --- |
| `LiDAR_DataACQ-3.2.1-udp-only-win64.zip` | 与本地文件一致 |
| `LiDAR_DataACQ-3.2.1-udp-only-third-party-sources.zip` | 与本地文件一致 |
| `LiDAR_DataACQ-3.2.1-udp-only-SHA256SUMS.txt` | 与本地文件一致 |

发布后通过 GitHub 接口核对三份附件的名称、上传状态、大小与 SHA-256，均匹配本地核验结果。验收沿用运行包解压后的干净 PATH 8 秒冒烟记录，stderr 与发行包基线逐字节一致。本地附件与冒烟记录位于 `dist/udp-only-3.2.1/`。

## 2026-12-07 Windows 3.2.1 远端构建与启动验证（用户定）

从主程序 `3354b95` 导出源码，在空目录使用 GitHub 固定源码构建 Windows x64 MSVC Release。实际参与构建的 13 项源目录、远端及完整提交均与声明匹配，未用本地源码覆盖。固定依赖与 `62b16d4` 验证时一致。

装配探针确认默认四台设备、三个任务及九个 CDL5 图页。exe 的版本资源为 3.2.1，导入表和启动时加载的模块均无 `libserialport.dll`。新 exe 离屏运行满 8 秒，stderr 与原启动基线逐字节一致。

构建、装配、依赖与冒烟记录位于 `build/udp-only-remote-3354b95/`。本阶段只验证构建及启动，未打包或打标签。

## 2026-12-07 UDP-only 远端固定提交构建（用户定）

从主程序 `62b16d4` 导出源码，在空目录按 CMake 声明从 GitHub 拉取依赖。核对实际参与编译的 13 项源码路径、远端和完整提交，未使用本地源码覆盖。HandleCore 为 `be2d310`，温控为 `100a675`，镭晟为 `ccb9b4a`。

Windows x64 MSVC Release 构建通过，exe 版本为 3.2.0。装配探针确认四台默认设备、三个任务和九个 CDL5 图页。exe 的导入表与启动时加载的模块均无 `libserialport.dll`。主程序离屏运行满 8 秒，stderr 与既有启动基线逐字节一致。

构建记录、`dependency-commits.json`、装配记录、DLL 导入表和 `smoke-result.json` 位于 `build/udp-only-remote-62b16d4/`。验证范围为构建、装配和启动，尚未生成该产物的发行包。

## 2026-12-07 四设备 UDP 构建（用户定）

正式目标只链接默认四台设备和三个任务对应的七个 QML 插件。主程序关闭 HandleCore 的串口目标，温控、镭晟只编入其 UDP 后端和页面。生命周期和仿真绘图探针继续配置完整的十二个官邸插件，并保留串口。打包脚本的 QML 导入路径与正式装配一致。

用本地 HandleCore `2e9275d`、TCM232Device `100a675` 和 RayshiningDevice `ccb9b4a` 源码覆盖，其余所用依赖沿用 3.2.0 固定源码。固定提交保持。现有温控和镭晟固定版本尚未提供纯 UDP 选项，当前构建需本地覆盖两个库。

Windows x64 MSVC Release 整编通过。正式 exe 的导入表保留 `wpcap.dll`，没有 `libserialport.dll`。在 PATH 不含 libserialport 的情况下离屏启动存活 8 秒，运行模块清单也没有 libserialport，标准错误与基线逐字节一致。既有装配探针核对四设备、三任务和九个 CDL5 图页通过。

设备生命周期探针完成完整装配和链接，仿真绘图探针核对了完整构建配置。温控纯串口配置完成构建，串口交付 CTest 1/1 通过。日志、导入表和 `smoke-result.json` 见 `build/udp-only-20261207/`。

## 2026-12-05 HandleCore 本地覆盖的主程序验证（用户定）

从主程序 `3ab883c` 导出源码，在独立目录用 Windows x64 MSVC 和 Ninja 构建 Release。构建只用本地回冻的 HandleCore `2e9275d` 替代固定版 `be2d310`，其余 17 项自有依赖逐项核对为 3.2.0 的固定提交，其中视强为 `dc185cf`、镭晟为 `17b4e89`。编译日志确认实际包含本地 HandleCore 的串口头，三个固定提交保持。视强和镭晟的测试改动留在各自仓库。

独立构建成功，新可执行文件离屏启动后存活 8 秒，标准错误与字体提示基线逐字节一致，标准输出为空。验证范围为 Release 构建和启动。依赖清单、构建日志和 `smoke-result.json` 位于 `build/local-handlecore-2e9275d/`。

## 2026-12-04 Windows 3.2.0 实测版（用户定）

`v3.2.0` 指向 `b89f079`。按依赖顺序推送并核对 17 个有新提交的仓库，UICore 使用已发布的固定提交。Windows/MSVC 从空目录拉取全部 18 项 GitHub 锁定源码，逐项核对完整提交号，Release 构建通过。入口 QML 使用 CMake 生成的参数直接检查通过，并行目标的 TCM232 元类型生成报错见 `qmllint.log`。

装配验证通过，覆盖 4 台设备、3 个任务、9 个 CDL5 图页及混合通道读数。CDL5 专项复跑 4/4，同一实采帧四束离线回放核对四路均匀保存和显示接缝。运行包和 ZIP 解压后均通过干净 PATH 的 8 秒启动检查。原启动入口使用同一可执行文件。

GitHub Release 附 Windows x64 运行包、第三方源码与 SHA256 清单。构建与验证日志见 `build/v320-release/`，本地归档见 `dist/`。[Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.2.0)

## 2026-12-04 CDL5 只在显示时拼接距离门（用户定）

CDL5 `b37699a` 对 6、15、30、60 m 四路分别计算并保存完整的 240 门。采集和风廓线 JSON 均为四路均匀轴。三组图继续按 6m、15m、30m 显示，15m 图在 3600 m 接入 60 m 槽下标 60 起的结果。

Windows/MSVC 的 CDL5 Release 构建、公开头编译、CTest 4/4 和配置的 QML 检查通过。QML 检查有 6 条已有的设备属性类型提示。四槽实采帧经四束 UDP 离线回放，核对四路采集和风廓线 JSON 以及接缝两侧的图表数据。合成数据另外验证了 3585 m 和 3600 m 各自使用的三门均值。详见 CDL5 的 `VALIDATION.md`。

主程序用配套本地源码完成 Release 构建、入口 QML 检查、离屏装配和 8 秒启动冒烟。装配核对 4 台设备、3 个任务、9 个图页及混合通道悬停值。正式程序的启动标准错误与基线逐字节一致。证据见主程序的 `build/display-only-splice-*`。

## 2026-12-04 CDL5 两段平滑拟合（用户定）

Algorithm `652b2b4` 增加 `GaussianParams` 外部初值入口。FamilyCore `ece70b7` 将均值谱的两路平滑和逐门粗、正式拟合放在 `DAQCollector`。CDL5 `917c705` 接入该入口，Hann 7 点谱粗拟合上限为 5 轮，高斯 3 点谱直接采用粗拟合参数。三门均值按装配后的谱行相邻关系计算。

Windows/MSVC Release 公开头与 CDL5 设备构建通过。Algorithm CTest 5/5，FamilyCore 处理、保存和算法专项 4/4，CDL5 4/4。以构建目录作为保存和流水线用例的临时目录。

四槽实采帧 `real-frame.bin` 通过四束 UDP 离线回放。采集、剖面 JSON 覆盖 240、240、420 门，原谱逐点匹配输入，900 门风速和 CNR 均为数值。四束回放与保存以 4 个 OpenMP 线程运行约 0.25 秒。详见 CDL5 `VALIDATION.md`。

## 2026-12-03 共用单轴平滑实现均值窗（用户定）

Algorithm `caead61` 增加 `smoothAverage()`。均值、Hann、高斯分别生成窗向量，统一交给 `smoothAlong()` 归一化并扫描网格。

Windows/MSVC Release 公开头编译与 Algorithm CTest 5/5 通过。平滑在 1、4 个 OpenMP 线程下通过，均值回归覆盖两个方向和两种窗口长度。FamilyCore 以配套本地源码运行径向风和功率谱专项，2/2 通过。

## 2026-12-03 单轴网格平滑（用户定）

Algorithm `c870082` 提供静态选轴的 `smoothAlong()`、`smoothHann()` 和 `smoothGaussian()`。每次按所选轴迭代，边缘取最近端点，交回同一具体类型的只读共享网格。FamilyCore `2c0c786` 将功率谱验证迁到单轴入口。

Windows/MSVC Release 公开头编译与 Algorithm CTest 5/5 通过。网格平滑以 1、4 个 OpenMP 线程核对两个方向、端点和两类窗口系数。FamilyCore 使用配套本地源码运行径向风和功率谱专项，2/2 通过。

## 2026-12-03 直接应用 LM 参数增量（用户定）

Algorithm `ce49e19` 通过 `ParameterRange::applyDelta(delta)` 直接累加并钳位 LM 求出的完整增量，删去固定步长倍率。增量更新、双向钳位和候选写回在现有拟合回归中验证。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 由参数范围计算拟合步进值（用户定）

Algorithm `3062808` 由 `ParameterRange::setValue(direction, step)` 计算并钳位候选值。拟合器传入 LM 增量和步长倍率 `1.0`，误差下降后直接接纳同区间内已校验的值。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，覆盖分数步长、双向钳位和候选写回。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 在参数副本上评估拟合候选（用户定）

Algorithm `7e5dcee` 每轮在参数副本上钳位候选值并计算真实误差，误差下降后才将各项值写回当前参数。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，覆盖拟合候选接受与拒绝。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 预测和平方误差统一使用列向量（用户定）

Algorithm `1d56c5c` 的 `predict()` 返回 `ColumnVector<SampleCount>`。初始和候选参数的平方误差均调用 `LinAlg::norm2(observed - predicted)`。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 主元高斯消元求解函数重命名（用户定）

Algorithm `3b0aef2` 将公开求解入口改名为 `LinAlg::solveByPivotedGaussianElimination()`，拟合器与换主元、奇异矩阵的现有测试改用该名称。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 线性求解直接接收方阵和列向量（用户定）

Algorithm `2705f6e` 的 `LinAlg::solve()` 按值接收 `Matrix<N, N>` 和 `ColumnVector<N>`，返回 `std::optional<ColumnVector<N>>`。消元换主元时同步交换右端项，拟合器分别组装并传入正规方程的两部分。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，冒烟覆盖换主元、奇异矩阵及解的列向量类型。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 线性求解并入矩阵头（用户定）

Algorithm `482a35b` 将增广矩阵求解 `LinAlg::solve()` 移入 `Matrix.h`，删除独立的 `LinearSystem.h`。核对迁移前后的求解函数实现一致。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 行列向量复用定长矩阵（用户定）

Algorithm `b7e3177` 用 `Matrix<1, N>` 与 `Matrix<N, 1>` 定义行列向量别名，移除专用 `Vec3` 和 `Mat3`。`SO3` 使用三阶方阵，分量通过只读入口访问。方阵提供单位矩阵及伴随矩阵求逆，三阶及以下按余子式展开行列式，保留三维求逆的 `1e-15` 判据。ChartCore `b3e1f7f`、FamilyCore `031f364`、SimCardDevice `02fd5bf`、cdl5Device `1c7c3cf` 迁移风层、旋转、标定、仿真和测试用法。

配套本地源码的 Windows/MSVC Release 构建通过。Algorithm CTest 5/5，ChartCore CTest 4/4，FamilyCore CTest 16/16，SimCardDevice 与 CDL5 各 4/4。ChartCore 的遥测拖动测试复跑通过。CDL5 流水线使用构建目录下的临时目录。模块边界探针补入 ChartCore 数据头路径后通过 1/1。

主程序 Release 整编未报告 C++ 编译警告，CTest 通过 8/8，Workbench QML 检查通过。离屏启动满 8 秒，标准错误为空。设备生命周期探针重新编译，CTest 通过 8/8。独立风廓线探针重新编译通过，十进制节点用例失败。改动前的头文件也将 `0.30000000000000004` 反查为 `3.0000000000000004`，因邻门缺测而返回空。证据见 `build-wind-history/matrix-types-baseline.log`。

## 2026-12-03 定长矩阵支持转置（用户定）

Algorithm `8de3abb` 的 `Matrix<Row, Col>::transpose()` 按值返回 `Matrix<Col, Row>`，将元素从 `[row][col]` 写到 `[col][row]`。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。编译期核对 `2×3` 矩阵转置后的 `3×2` 类型和全部六个元素。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 方阵提供行列式与代数余子式（用户定）

Algorithm `46c77d0` 在 `Matrix.h` 中加入 `SquareMatrix<N>`，公开继承 `Matrix<N, N>`。行列式采用选主元消元，代数余子式按零基行列删除对应行列并乘符号。一阶方阵的代数余子式为 `1`。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。编译期验证覆盖换行后的行列式符号、删行列次序、奇异矩阵、极小非零主元和一阶方阵。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 定长矩阵支持标量除法（用户定）

Algorithm `4fb2431` 的 `matrix / scalar` 返回 `std::optional<Matrix<Row, Col>>`。除数绝对值小于 `1e-12` 时返回空，其余逐元素相除。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。测试覆盖普通负除数的全部结果元素、正负零、阈值及其内侧。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 定长矩阵支持加减和数乘（用户定）

Algorithm `216e911` 为 `LinAlg::Matrix<Row, Col>` 加入同尺寸矩阵逐元素加减及 `matrix * scalar`。三种操作均按值返回同尺寸矩阵。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。编译期核对 `2×3` 矩阵三种操作的全部元素和结果类型，并拒绝同元素数但行列不同的矩阵加减。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 矩阵行列数要求为正（用户定）

Algorithm `f39e6d9` 将正行列数设为 `Matrix` 类型约束，删除取行和乘法里的零尺寸分支。`bc70c07` 移除行列乘积上界检查，最终约束为 `Row > 0 && Col > 0`。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，编译期断言覆盖零行、零列拒绝及矩形相乘。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 定长矩阵支持矩形相乘（用户定）

Algorithm `e16c894` 在 `LinAlg::Matrix<Row, Col>` 中加入 `operator*`。右矩阵的行数与左矩阵的列数相同，所得矩阵保留左侧行数和右侧列数。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。编译期核对 `2×3` 乘 `3×4` 的形状和八个元素，并覆盖不匹配内维、结果尺寸乘积溢出和零内维。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 定长矩阵使用连续数组（用户定）

Algorithm `3bc936d` 将 `LinAlg::Matrix<Row, Col>` 的存储改为单个 `std::array<double, Row * Col>`。矩阵按行主序排列，左值矩阵提供定长行视图。消元换主元时交换两行的元素。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，覆盖乘积溢出拒绝、相邻行连续、零列和换主元求解。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 Math 提供行列定长矩阵（用户定）

Algorithm `acb26c6` 在 `Math/Matrix.h` 的 `Vec3` 前加入 `LinAlg::Matrix<Row, Col>`。类型默认零初始化，通过 `[row][col]` 访问元素。正规方程返回 `Matrix<N, N + 1>`，通用求解直接接收该类型。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。Math 冒烟覆盖定长矩阵的换主元求解和奇异方程。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 通用线性求解归 Math（用户定）

Algorithm `da29e5a` 的 `Math/LinearSystem.h` 提供 `LinAlg::solve()`。求解器按值接收定长增广矩阵并返回解，选主元及回代沿用原判据。拟合器组装带阻尼的正规方程并调用通用求解器取得参数增量。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，Math 冒烟覆盖需要换主元的方程和奇异方程。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 主循环求值后组装正规方程（用户定）

Algorithm `90e3682` 的拟合主循环调用 `evaluate()` 返回整行函数值与偏导。`normalEquations()` 以只读引用接收求值结果，结合观测和阻尼组装增广矩阵。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。单轮回归核对两次整行预测和一次整行组合求值。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 整行预测按值返回定长数组（用户定）

Algorithm `9a1a2d9` 的 `predict()` 直接返回 `std::array<double, SampleCount>`。平方误差在调用期间借用定长观测和预测视图，拟合器移除了独立预测缓冲的堆分配。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。FamilyCore 径向风算法和功率谱测试通过 2/2。

## 2026-12-03 拟合要求编译期确定样本数（用户定）

Algorithm `99511f7` 移除动态长度实例和推导入口。`LeastSquaresFit` 和 `GaussFit` 以定长视图接收样本，预测缓冲按类模板给出的点数分配。径向风按 `Frequency::count` 实例化高斯。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。编译期断言覆盖动态视图和长度不符时的拒绝，运行回归覆盖定长子视图、空谱和短谱。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 样本数提到拟合类模板（用户定）

Algorithm `7ab7ddd` 将样本数放入 `LeastSquaresFit<N, SampleCount>`，统一 `fit()`、整行预测和误差比较的视图长度。高斯以 `GaussFit<SampleCount>` 接入，动态长度用 `std::dynamic_extent`。FamilyCore `fdc5cff` 按频点数实例化高斯拟合器。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。编译期核对定长与动态类型推导，并确认定长高斯拒绝不同长度的 `span`。FamilyCore 径向风算法和功率谱测试通过 2/2，配置仍报告 Qt6TaskTree 和 GuiPrivate 提示。

## 2026-12-03 模型直接实现整行预测（用户定）

Algorithm `43b2331` 将 `predict()` 收紧为纯虚函数，模型对一组参数一次写满调用方借出的预测视图。线性和平方测试模型也直接提供整行实现。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 拟合预测一次填满整行（用户定）

Algorithm `89e7aab` 用虚函数 `predict()` 填满已有预测视图。高斯在循环外取出四个参数，直接写整行函数值。默认实现逐点取组合求值的函数值，正规方程使用组合求值的函数值和偏导。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，单轮回归核对初始与候选各一次整行预测，并验证依靠默认预测的模型。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 拟合直接迭代参数范围（用户定）

Algorithm `d2e8465` 在按值传入的 `ParameterRanges` 上钳位并试写候选。拒绝候选时恢复本轮备份的参数值，最终返回该 `const ParameterRanges`。模型直接借读范围对象，高斯以拟合结果的值构造现有 `Params`。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。平方模型的首个候选增大误差，回归断言返回的范围恢复初值。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 参数范围直接更新候选值（用户定）

Algorithm `a4ef638` 的 `ParameterRange` 直接持有 const 上下界和可更新的值。构造和候选更新共用 `setValue()`，钳位后为有限值才覆写。迭代器复用一份本地范围，候选误差下降后才替换当前系数。范围对象可拷贝、移动构造，固定上下界使整对象赋值受限。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，覆盖向两端更新、拒绝 NaN 和无界无穷时保留原值。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 拟合误差比较等长视图（用户定）

Algorithm `33e2e6f` 用两份共用样本数模板参数的 `span` 计算平方误差。每次拟合分配一份预测缓冲并在候选之间复用，动态入口按观测长度建立缓冲。FamilyCore `67baaf4` 按频点数以定长只读视图借用谱行。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，包含定长和动态拟合。编译探针接受同宽定长视图，拒绝不同宽度以及定长与动态视图混用。FamilyCore 径向风算法与功率谱测试通过 2/2，配置有 Qt6TaskTree 缺失及 GuiPrivate 版本提示。

## 2026-12-03 拟合初值有效性归范围对象（用户定）

Algorithm `409b195` 在 `ParameterRange` 构造时检查钳位后的初值，仍非有限时抛出 `std::domain_error`。迭代器直接读取初值。高斯遇到这类初值时交回原预分析结果。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，覆盖有限边界钳位无穷初值、拒绝 NaN 与无界无穷初值、高斯非有限谱行的原有返回行为。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 拟合范围公开使用 Vec3 分量（用户定）

Algorithm `1032dc2` 的 `ParameterRange` 公开继承 `LinAlg::Vec3`，构造时明确接收下界、初值、上界，校验和钳位完成后写入基类。迭代器直接读取分量。候选投影使用两端比较，应对公开基类可整体赋值的接口。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，覆盖公开继承、三值构造、基类分量读回和反序拒绝。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 构造拟合参数范围时校验并钳位（用户定）

Algorithm `911c210` 以私有继承 `LinAlg::Vec3` 的 `ParameterRange` 持有下界、初值和上界。构造时抛出 `std::invalid_argument` 拒绝非法区间，合法区间先钳住初值再交给拟合。候选参数复用范围对象的钳位操作。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，包括构造时的两端钳位和反序拒绝，以及禁止公开转回 `Vec3&` 的编译期断言。FamilyCore 径向风算法与功率谱测试通过 2/2。

## 2026-12-03 拟合误差和正规方程采用不同求值入口（用户定）

Algorithm `a864273` 的误差计算调用 `valueAt()`，默认从 `evaluate()` 取函数值。高斯覆写 `valueAt()`，用与组合求值相同的指数表达式直接算值。正规方程通过 `evaluate()` 一次取得值和偏导。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5。三样本单轮测试核对了六次只求值和三次组合求值，线性模型继续验证默认实现。FamilyCore 的径向风算法与功率谱测试通过 2/2。

## 2026-12-03 拟合参数以只读三元组输入（用户定）

Algorithm `5d39188` 用 `std::array<LinAlg::Vec3, N>` 合并下界、初值和上界。每次拟合开始时从只读输入取出初值，迭代只更新局部系数。高斯目标序列通过 `std::span<const double>` 借用，频点下标和峰宽使用 bin。

Windows/MSVC Release 公开头编译通过，Algorithm CTest 通过 5/5，覆盖高斯初值、求值和上下界投影。FamilyCore 的径向风算法与功率谱测试通过 2/2。

## 2026-12-03 两遍平滑使用独占暂存缓冲（用户定）

Algorithm `88f84cc` 让 `smoothGrid()` 独占连续双精度堆缓冲。行步骤通过定长视图写入，列步骤借用 `std::span<const double>` 读取并构造最终的 `Grid`。保留权重归一化、边界延拓和 OpenMP 逐行并行。

Windows/MSVC 和 Linux/GCC 的公开头编译及 Algorithm CTest 各通过 5/5，覆盖两遍平滑的数值、边界和输入为空。临时多构造一个 `Grid` 时，新增的构造次数断言用例失败。Windows 重新构建并运行 FamilyCore 的 `family_spectrum`，通过 1/1。

## 2026-12-03 二维网格从类型读取列轴参数（用户定）

Algorithm `6dd3c37` 删除 `Grid2D::columnAxis`。行轴对象 `rowAxis` 继续供非均匀曲面读取坐标，列轴参数通过 `ColumnAxisType` 读取。主程序生命周期探针使用 `Frame::ColumnAxisType::count` 核对仿真谱帧列数。

Windows/MSVC 和 Linux/GCC 的 Algorithm 公开头编译和 CTest 各通过 5/5。用实际 `SimCardChannels` 帧和配置编译通过了轴检查。Windows 以相邻仓库源码重建生命周期探针，`device_lifecycle` 通过 1/1。

## 2026-12-03 一维数组固定为双精度（用户定）

Algorithm `be1ba16` 将 `Array1D` 收为单轴模板，底层数组和 `Base` 都使用 `std::array<double, Axis::count>`。既有计算、绘图和保存调用沿用 `Array1D<Axis>`。

Windows/MSVC 和 Linux/GCC 的 Algorithm 公开头编译及 CTest 各通过 5/5。Windows 的 FamilyCore 公开头、`family_spectrum` 与 `saving_contract` 通过。ChartCore 公开头和 `wind` 通过，风图用例包含底层数组份额的同址和保活检查。

## 2026-12-03 单调轴共用非模板反查接口（用户定）

Algorithm `cb3c5b9` 将 `MonotonicMapping` 改为非模板基类，线性轴和单调表共用反查接口。点数由 `Mapping<Count>` 提供，`MonotonicMappingLike` 要求满足 `MappingLike` 并公开、无歧义地继承反查基类。已逐行核对两种 `indexAt()` 实现。

Windows/MSVC 和 Linux/GCC 的 Algorithm 增量构建、公开头编译与 CTest 各通过 5/5，包含通过共同基类引用反查的断言。Windows 的实际 `windAt()` 探针通过线性轴、递增表和递减表插值检查，并确认只实现反查的类型无法通过 `MonotonicMappingLike`。SimCardDevice 的 `sim_forward` 和 `sim_synthesis` 均通过。

## 2026-12-02 通用轴准入与线性判定分离（用户定）

Algorithm `fb4b13b` 让 `MappingLike` 只检查点数、公开继承与默认构造，由 `LinearMappingLike` 判定线性。表轴重载已删除。独立轴可以通过通用约束。FamilyCore `394bf1c` 从实际文件读回 `ranges`、`freqs`、`winds` 及缩放后的 `heights`，核对它们由 `at()` 取值。已有线性和表轴的 JSON 格式继续由原回归检查。

Windows/MSVC 和 Linux/GCC 的 Algorithm 公开头编译及 CTest 各通过 5/5。Windows 的 FamilyCore 使用新生成的入口夹具，通过 CTest 16/16。ChartCore 的既有图表回归通过 4/4。主程序 Release 增量构建通过，离屏装配核对四个设备、三个任务和九个图页。主程序 8 秒离屏启动冒烟通过，标准错误与字体提示基线一致。

## 2026-12-02 普通表直接使用 TableMapping（用户定）

Algorithm `36d11c3` 删除任意表的空子类及对应的分类和继承断言。普通表直接用 `TableMapping` 验证查值、插值、折返与非有限表值，并核对它和单调表共用坐标数组。FamilyCore `001c8da` 的逐点风速测试也直接使用 `TableMapping`。

Windows/MSVC 和 Linux/GCC 均通过 Algorithm 公开头编译、单调表编译拒绝检查和 CTest 5/5。Windows/MSVC 的 FamilyCore 增量构建通过，隔离上次生成的入口测试夹具后 CTest 通过 16/16。主程序 Release 增量构建、`laser_assembly` 与 8 秒离屏启动冒烟通过，启动标准错误与字体提示基线一致。

## 2026-12-02 单调表在断言中检查有限性（用户定）

Algorithm `2324190` 让比较器仅按首尾坐标选型，有限性检查直接写在静态断言中，通过后才执行排序检查。

Windows/MSVC 和 Linux/GCC 的公开头、既有单调表编译拒绝检查及 CTest 各通过 5/5。两平台对照确认，无穷、静默 NaN 和信号 NaN 样本均触发单调表断言。主程序 Release 增量构建及 8 秒离屏冒烟通过，启动标准错误与上轮一致。

同日，Algorithm `2856b07` 折平平轴提前返回后的分支，精确命中仍先于前驱读取。Windows/MSVC 和 Linux/GCC 的公开头及 CTest 各通过 5/5，覆盖平轴、首点和重复尾值。主程序 Release 增量构建和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

同日，Algorithm `02ecff3` 将等于首点的查询纳入提前返回，保留其余精确命中。Windows/MSVC 和 Linux/GCC 的编译期对照确认递增、递减表的重复坐标仍取第一项，跨正负极大有限值的精确命中仍返回下标。两平台 CTest 各通过 5/5。主程序 Release 增量构建和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

同日，Algorithm `e99a55b` 注明首点与末点等值的处理缘由，并在编译期核对递减表 `{30, 15, 15}` 查询 `15` 返回下标 `1`、查询 `14` 返回下标 `2`。Windows/MSVC 和 Linux/GCC 的公开头、编译拒绝检查及 CTest 各通过 5/5。主程序 Release 增量构建和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

同日，Algorithm `1439c6c` 将表轴二分调用换为 `std::ranges::lower_bound`。Windows/MSVC 和 Linux/GCC 均通过递增及递减表的重复尾值断言，公开头与 CTest 各通过 5/5。主程序 Release 增量构建和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 坐标项数与末点下标统一（用户定）

Algorithm `a6bb162` 让表轴直接以坐标项数为 `count`，线性轴与表轴的插值、反查都以 `count - 1` 为末点。ChartCore `09c693d` 以末点坐标交付 `rangeStop`，非均匀配置逐点给坐标。单点图使用既有桶宽生成可绘制视窗。CDL5 `7d89966` 的混合表为 420 项，3600 m 处切换，末项 14340 m。FamilyCore `cbbd120` 同步预期，保存仍按数据点逐项写出。

Windows/MSVC 与 Linux/GCC 的 Algorithm 公开头、编译期反例和 CTest 各通过 5/5。Windows 的 ChartCore 公开头、`module_smoke`、`wind`，FamilyCore 功率谱和保存，以及 CDL5 Collector 和离屏图页测试均通过。主程序 Release 增量构建、`laser_assembly`、入口 QML 检查与 8 秒离屏冒烟通过，类型注册警告和启动标准错误与上轮一致。

风廓线探针编译通过，完整运行触发既有小数网格精确节点断言。临时副本隔离该用例后，其余检查通过，包含三项坐标的递减表。

## 2026-12-02 表映射命名与继承检查（用户定）

Algorithm `a2e4309` 将共同基类、单调表和任意表分别命名为 `TableMapping`、`MonotonicTableMapping` 和 `ArbitraryTableMapping`。任意表接受各种坐标顺序，包括恰好单调的表。单调表经共同基类继承 `Mapping`，另从独立接口 `MonotonicMapping` 提供反查。FamilyCore `da64d22` 和 CDL5 `47994d6` 适配新类型名。

Windows/MSVC 和 Linux/GCC 的 Algorithm 公开头、无歧义转换断言、单调表编译拒绝检查及 CTest 各通过 5/5。Windows 的 FamilyCore 功率谱和保存、CDL5 Collector、主程序 Release 增量构建、`laser_assembly`、入口 QML 检查和 8 秒离屏冒烟均通过。类型注册警告和启动标准错误与上轮一致。

风廓线探针编译通过，完整运行触发已有的线性小数网格断言。临时副本隔离该用例后，其余检查通过，包含改名后的递减表轴查询。

## 2026-12-02 普通表与单调表共用基类（用户定）

Algorithm `6096cf0` 让 `NonLinearMappingBase<Generator>` 直接生成并保存坐标，实现两类表的正向查值。单调子类通过静态断言校验基类的坐标，并实现独立反查接口 `MonotonicMapping<Count>`。`MonotonicMappingLike` 同时要求正向和反查能力。

Windows/MSVC 和 Linux/GCC 的公开头及 CTest 各通过 5/5。编译期验证两类表继承同一个基类并共享数组，普通表接受折返和非有限坐标，单调表按预期触发断言。Windows 的 FamilyCore 功率谱和保存、CDL5 Collector、仿真公开头、`sim_forward` 和 `sim_synthesis` 均通过。主程序 Release 增量构建、`laser_assembly`、入口 QML 检查和 8 秒离屏冒烟通过，类型注册警告和启动标准错误与上轮一致。

## 2026-12-02 表生成器改用结构约束（用户定）

Algorithm `f421f5d` 删除 `TableGenerator` 基类。具体生成器直接声明静态 `size` 和 `makeCoordinates()`，由 `TableGeneratorLike` 核对至少两项和返回类型。坐标按生成器类型静态共享，普通表和单调表引用同一数组。CDL5 `6cb30d9` 与 FamilyCore `3fdf6e4` 迁移具体生成器和测试夹具。

Windows/MSVC 和 Linux/GCC 的 Algorithm 公开头、编译期正反例及 CTest 各通过 5/5。验证零项和一项被拒绝、两项形成一点轴、坐标同址。Windows 的 FamilyCore 功率谱和保存、CDL5 Collector、主程序 Release 增量构建、`laser_assembly`、入口 QML 检查及 8 秒离屏冒烟通过。主程序类型注册警告和启动标准错误与上轮一致。

独立风廓线探针编译通过，完整运行仍触发上轮已用旧源码复现的线性小数网格断言。仅在临时副本隔离该用例后，其余检查通过，包含本轮迁移的递减表轴查询。

## 2026-12-02 表生成器使用 CRTP（用户定）

Algorithm `44c630f` 在 `TableGenerator<Derived, N>` 中调用具体类型的静态 `makeCoordinates()` 并保存一份坐标表。表轴直接引用 `Generator::coordinates`。CDL5 `299ce04` 迁移混合距离门的原有分段公式，FamilyCore `f3a5163` 和主程序同步适配测试夹具。

Windows/MSVC 和 Linux/GCC 的 Algorithm 公开头、编译正反例及 CTest 各通过 5/5。验证删除默认构造的生成器仍可用，缺少生成函数或返回错误长度时被拒绝，普通表和单调表的坐标同址。Windows 的 FamilyCore 功率谱和保存、CDL5 Collector、主程序 Release 增量构建、`laser_assembly`、入口 QML 检查和 8 秒离屏冒烟通过。主程序类型注册警告和启动标准错误与上轮一致。

风廓线探针编译通过，完整运行命中已有的线性小数网格精确节点断言。用改动前的 Algorithm `7da1971` 头文件和主程序 `ab914d3` 原测试源码按同一编译配置重编，也复现同一断言。仅在临时副本隔离该用例后，其余用例全部通过，包含迁移后的递减表轴查询。

## 2026-12-02 表轴直接引用生成器坐标表（用户定）

Algorithm `7da1971` 删除 `TableEdges`，将静态坐标表归到 `TableGenerator` 并按具体生成器类型区分。普通表和单调表通过常量引用共用同一份数组。表类型由纯虚 `operator()` 的固定返回值推导，MSVC 的 `C4268` 在重跑时消失。

Windows/MSVC 和 Linux/GCC 的公开头、单调表编译拒绝检查及 CTest 各通过 5/5，坐标表同址断言通过。主程序 Release 增量构建、`laser_assembly` 及 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 生成器入口约束表长（用户定）

Algorithm `cf44d96` 将坐标项数下限收到 `TableGenerator<N>` 的模板约束。零项和一项在计算点数前被拒绝，两项坐标形成一点轴。`Mapping<Count>` 继续要求正点数。

Windows/MSVC 和 Linux/GCC 的公开头、既有单调表编译拒绝检查及 CTest 各通过 5/5。Windows 的 `saving_contract` 在默认临时目录下创建失败，给测试进程指定构建目录下的临时区后通过，包含单频点保存。主程序 Release 增量构建及 8 秒离屏冒烟通过，启动标准错误与上轮一致。

同日，Algorithm `bc12a13` 将 `Mapping` 的正点数判据移入 `requires`。Windows/MSVC 和 Linux/GCC 都验证 `Mapping<0>` 被拒绝、`Mapping<1>` 及两项坐标表放行。公开头与 CTest 各通过 5/5。主程序 Release 增量构建和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 单调轴使用纯虚反查（用户定）

Algorithm `5f32d81` 新增 `MonotonicMapping<Count>`，由纯虚 `indexAt()` 约束线性轴和单调表轴。两种表轴按生成器共享一份静态坐标表。SimCardDevice `cc076ae` 从帧已有的轴对象反查，FamilyCore `d863f28` 和 CDL5 `518004a` 同步适配测试。

Algorithm 在 Windows/MSVC 和 Linux/GCC 的公开头构建、两项编译拒绝及 CTest 各通过 5/5。新增断言验证经基类反查、普通表的同名函数反例及同一生成器的表地址共用。Windows 的 FamilyCore 功率谱、CDL5 Collector、SimCardDevice 公开头、`sim_forward` 与 `sim_synthesis` 通过。主程序 Release 增量构建、`laser_assembly`、入口 QML 检查及 8 秒离屏冒烟通过。类型注册警告和启动标准错误均与上轮一致。

## 2026-12-02 非线性轴共用编译期比较器（用户定）

Algorithm `3e4c091` 在编译期先检查坐标有限性，再选定排序方向。单调校验只调用一次 `is_sorted`，越界判断和二分共用同一个比较器。

Windows/MSVC 和 Linux/GCC 配置时均通过普通表编译对照，并确认首尾相等的折返表及含无穷坐标的表触发单调映射的静态断言。公开头编译及 CTest 各通过 5/5。Windows 的 FamilyCore 功率谱、CDL5 Collector、主程序 Release 增量构建、`laser_assembly` 和 8 秒离屏冒烟均通过，启动标准错误与上轮一致。

同日，Algorithm `c9bc76d` 将单调判定直接写入 `static_assert`。Windows/MSVC 和 Linux/GCC 均通过普通表编译对照，两项反例命中内联后的断言，公开头编译及 CTest 各通过 5/5。主程序 Release 增量构建和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 非线性反查按轴向判界（用户定）

Algorithm `8048dd1` 在编译期选定比较器，供严格越界判断和二分共用。平轴的有限输入返回 0，精确命中取第一个匹配项，区间内通过迭代器取相邻点。

Windows/MSVC 和 Linux/GCC 的公开头编译及 CTest 各通过 5/5。回归覆盖递增、递减、重复尾值、正负有限极值、平轴和非有限输入。Windows 的 FamilyCore 功率谱测试、CDL5 Collector 测试及主程序 Release 增量构建、`laser_assembly` 和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 线性反查使用 std::clamp（用户定）

Algorithm `f812c45` 保留零步长返回 0 的入口，非零步长直接按公式换算并用 `std::clamp` 限制到覆盖区间。

Windows/MSVC 和 Linux/GCC 的公开头编译及 CTest 各通过 5/5。Linux 编译期检查覆盖正、负、零步长、区间内下标和上下界，Windows 上 FamilyCore 的 `family_spectrum` 通过。主程序 Release 增量构建与 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 区间内使用 std::lerp（用户定）

Algorithm `5433e5c` 检查下标的有限性并直接返回边界值，区间内将相邻坐标和小数部分交给 `std::lerp`。

Windows/MSVC 和 Linux/GCC 的公开头编译及 CTest 各通过 5/5。Linux 探针验证了异号有限极值的插值中点、两端返回和非有限下标。主程序 Release 增量构建、`laser_assembly` 和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

同日，Algorithm `2494446` 将小数部分直接作为 `std::lerp` 的第三个参数。Windows/MSVC 和 Linux/GCC 的公开头编译及 CTest 各通过 5/5。主程序 Release 增量构建与 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 插值直接返回两个端点（用户定）

Algorithm `515077d` 先检查有限性，再在边界直接返回 `at(0)` 或 `at(count)`。区间内用原始下标计算整数部分和小数部分。

Windows/MSVC 和 Linux/GCC 的公开头编译及 CTest 各通过 5/5。Linux 验证了精确及越过两端、相邻表项为无穷、区间内插值和非有限下标。主程序 Release 增量构建、`laser_assembly` 和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 插值直接返回覆盖终点（用户定）

Algorithm `a8b99f1` 先检查下标的有限性，达到或超过覆盖终点时返回 `at(count)`。其余下标只钳制下界，再按 `low` 和 `low + 1` 取数。

Windows/MSVC 和 Linux/GCC 的公开头编译及 CTest 各通过 5/5。Linux 边界探针通过，覆盖负下标、区间内插值、精确及越过终点、非有限下标和无穷表轴终点。主程序 Release 增量构建、`laser_assembly` 和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 映射模板点数统一为 size_t（用户定）

Algorithm `eff0172` 将基类和线性轴的模板点数改为 `std::size_t`，保留正点数约束。表轴先要求生成器至少有两项，再使用 `Generator::size - 1`。插值以整数 `count` 读取覆盖终点，二维网格在编译期拒绝行列乘积溢出。

Windows/MSVC 和 Linux/GCC 的公开头编译及 CTest 各通过 5/5。编译期覆盖空表、单项表、两项表、最大点数的插值终点和网格尺寸溢出。GCC 探针确认零点数线性轴触发正点数断言。使用本地 Algorithm 的主程序 Release 增量构建、`laser_assembly` 和 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-02 映射点数改用 size_t（用户定）

Algorithm `796b3b6` 将 `Mapping::count` 改为 `std::size_t`。插值直接以 `count` 为上界，保留非有限输入检查，模板参数继续检查点数为正。FamilyCore `ea34132` 和 ChartCore `80e5bc7` 在有符号 OpenMP 循环和 Qt 尺寸边界转换。CDL5 `8815bd5` 及主程序装配夹具用 `std::size_t` 遍历轴。

Algorithm 在 Windows/MSVC 和 Linux/GCC 各通过 5/5。Windows 上 FamilyCore 公开头编译及测试通过 4/4，ChartCore 通过 2/2，CDL5 Collector 通过 1/1。主程序 Release 增量构建及 `laser_assembly` 通过，8 秒离屏启动冒烟的标准错误与上轮一致。

## 2026-12-02 表轴使用虚生成器接口（用户定）

Algorithm `fb87163` 的 `TableGenerator<N>` 以纯虚 `operator()` 规定返回 `std::array<double, N>`，`TableGeneratorLike` 检查公开继承和默认构造。表轴在编译期通过该接口生成坐标表。FamilyCore `0bcc61f` 和 CDL5 `68e0055` 接入生成器类型。

Algorithm 在 Windows/MSVC 和 Linux/GCC 各通过 5/5。GCC 编译探针验证错误的数组元素类型和运行时生成均被拒绝。FamilyCore 公开头、功率谱和保存，CDL5 Collector，主程序 Release 构建、Qt 装配和 8 秒启动冒烟均通过。

风廓线专项仍失败于线性小数网格精确节点断言。用改动前的 Algorithm `5e4eec4` 头文件及原测试源码复跑，得到相同错误。单独隔离该断言的临时副本中，其余用例通过，包括新的递减表轴生成器。

## 2026-12-01 表轴生成函数限定返回 double 数组（用户定）

Algorithm `3a6c188` 约束所有表轴入口，要求生成函数可在编译期调用并按值返回 `std::array<double, N>`。点数从返回类型推导，类型签名继续使用生成函数。

Algorithm 在 Windows/MSVC 和 Linux/GCC 各通过 5/5，编译期用例拒绝 float 数组和运行时生成函数。FamilyCore 公开头、功率谱和保存测试通过。主程序 Release 构建、装配测试及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 风羽高度上下界来自同一个轴（用户定）

ChartCore `f593658` 用 `at(rangeMask)` 和 `at(count)` 读取空图的两端，以同一个显示原点换算并传给风羽图。无遮蔽时显示原始起始高度，遮蔽时以首个可见门为原点。有帧后从投影高度算两界。旧配置省略 `minHeight` 时按 0 m 解释。

Windows ChartCore 的风图和曲面测试通过。回归核对非零起点、空图跨度及遮蔽前后的投影上下界。CDL5、仿真、国耀双路和国耀两规格独立页面测试通过。主程序 Release 增量构建、装配测试与 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 映射覆盖终点经 at 取得（用户定）

Algorithm `afeb385` 删除线性轴和表轴的 `stop` 成员。ChartCore `1943f72` 在绘图规格中用 `at(count)` 取得覆盖终点，并按显示原点换算 `rangeStop`。FamilyCore `af5cf6c` 与 CDL5 `58a599d` 核对覆盖终点。

Algorithm 在 Windows/MSVC 和 Linux/GCC 各通过 5/5。FamilyCore 功率谱、CDL5 Collector、主程序 Release 构建、装配测试和 8 秒启动冒烟通过，标准错误与上轮一致。

## 2026-12-01 线性轴直接反查分数下标（用户定）

Algorithm `363fa98` 移除线性反查的非有限输入检查和小步长阈值。零步长用静态分支，非零步长直接换算并钳位。FamilyCore `3dd4b21` 核对两种步长的编译期结果。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，Linux 检查覆盖 NaN、正负无穷、极小和零步长。FamilyCore 功率谱测试、仿真 `sim_forward`、主程序 Release 构建及 8 秒启动冒烟通过，标准错误与上轮一致。

## 2026-12-01 依据继承关系区分轴类型（用户定）

Algorithm `01a0312` 删除轴上的 `uniform` 标志，`MappingLike` 接受线性与表轴家族，`LinearMappingLike` 供调用方判断线性轴。FamilyCore `b5d1601`、ChartCore `7e62234` 和 CDL5 `1bbf502` 接入类型判断。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，覆盖线性和两种表轴以及未归类映射。FamilyCore 公开头、功率谱和保存测试通过，验证线性派生轴和表轴各走对应的 JSON 布局。ChartCore 曲面冒烟和风图测试、CDL5 Collector 测试、主程序 Release 构建及装配测试和 8 秒启动冒烟通过，标准错误与上轮一致。

## 2026-12-01 映射基类统一要求正点数（用户定）

Algorithm `f22737b` 将正点数断言移到 `Mapping<Count>`，线性和表轴共用这一要求。`MappingLike` 依靠基类纯虚 `at()` 和具体轴可构造约束，删除重复查值表达式。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，覆盖 `1×2` 平滑。GCC 编译探针确认零点数、负点数和单元素边界表都从基类被拒绝，抽象轴不满足概念。FamilyCore 公开头、功率谱和保存测试通过。主程序 Release 构建、装配测试和 8 秒启动冒烟通过，标准错误与上轮一致。

## 2026-12-01 映射基类持有静态点数（用户定）

Algorithm `caf9147` 将静态 `count` 收进 `Mapping<Count>`。线性轴直接传点数，表轴用边界表长度减一。基类插值用静态点数和虚 `at()`。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5。基类引用取值覆盖线性轴和两种表轴，GCC 探针验证静态点数不符的派生类型不满足约束。FamilyCore 公开头、功率谱和保存测试通过。主程序 Release 构建、装配测试和 8 秒启动冒烟通过，标准错误与上轮一致。

## 2026-12-01 映射通过轴对象虚函数取值（用户定）

Algorithm `de5649d` 的普通 `Mapping` 基类通过 `at()` 和 `pointCount()` 统一插值。轴类型保留静态 `count` 供网格定长，非线性两支共用同一个表基类。FamilyCore `5de09c0`、ChartCore `3f4ec2f`、SimCardDevice `2bf0835` 和 CDL5 `5535554` 适配对象调用。

Algorithm 在 Windows/MSVC 和 Linux/GCC 各 5/5，编译期断言覆盖从基类引用插值。Windows FamilyCore 公开头、功率谱和保存测试、ChartCore 曲面和风图测试、仿真 `sim_forward` 及 CDL5 Collector 测试通过。主程序 Release 构建、`laser_assembly` 与 8 秒离屏冒烟通过，启动标准错误与上轮一致。

## 2026-12-01 映射按线性轴和表轴分层（用户定）

Algorithm `3983884` 用 `NonLinearMappingBase` 共用 `NonLinearMapping` 和 `TableMapping` 的表及正向接口。`MonotonicMappingLike` 接受带反查的线性轴和已校验的单调表轴。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，编译断言覆盖继承关系和任意表伪装反查的拒绝。GCC 单独确认折返表触发单调轴断言。FamilyCore 的公开头、功率谱和保存测试，CDL5 Collector 测试，以及主程序 Release 增量构建和 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 平滑权重数值由调用方负责（用户定）

Algorithm `a4477ba` 移除平滑自己的权重符号及权重和有限性检查。读取 `Vec3` 除法结果前仍确认其有值。负权重和非有限权重用例验证可完成调用，不约束其数值结果。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，Linux 平滑用例以 1 和 4 线程通过 ASan、LSan、UBSan。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 平滑权重直接除以权重和（用户定）

Algorithm `58e785f` 删除按最大项缩放。行、列权重分别用 `Vec3::operator/` 除以各自的和，使用普通权重验证归一化。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 直接归一化行列权重（用户定）

Algorithm `0f2bb64` 在 `smoothGrid()` 内直接校验和归一化两轴权重，删除临时数组和遍历。两轴各按自己的最大项缩放，再用 `Vec3` 除以权重和。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，覆盖极大、极小及无效权重。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 平滑直接使用网格行列数（用户定）

Algorithm `cc31ce7` 的两遍循环直接使用网格的静态行列数，格点读写在列循环内。零行或零列的有效输入返回独立空网格。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5。Linux 平滑用例以 1 和 4 线程通过 ASan、LSan、UBSan。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 零格点平滑交付新网格（用户定）

Algorithm `491d78d` 让零行或零列的有效输入也由两遍平滑分配结果。零格点时循环没有迭代，结果持有独立的空网格。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5。Linux 平滑用例以 1 和 4 线程通过 ASan、LSan、UBSan，覆盖零行、零列和一行两列。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 零格点平滑返回空指针（用户定）

Algorithm `5681f0b` 令两遍平滑在分配前一并拒绝空指针、零行和零列。正尺寸继续使用最近端点延拓，一行两列也可执行。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，常规用例验证零行、零列返回空指针和一行两列的数值。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 平滑各遍在解引用前判空（用户定）

Algorithm `30c2164` 将指针判空放到各遍平滑的入口，`smoothGrid()` 归一化权重后直接串接两遍。零格点时由最后一遍独立创建空结果。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，直接验证两遍和组合入口均能接收空指针。GCC 另验证零行、零列均返回独立空网格。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 平滑复用 Vec3 除法（用户定）

Algorithm `41d1d20` 删除 `normalizeWeights()`。两轴都在 `smoothGrid()` 中先按最大项缩放，再通过 `Vec3::operator/` 归一化。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，两端以 1 和 4 线程验证平滑数值，覆盖最大有限权重与最小正权重。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 平滑权重统一使用 Vec3（用户定）

Algorithm `0c302ba` 复用 `LinAlg::Vec3` 表示归一化结果和两遍平滑的权重。普通网格编译测试核对两遍的签名。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，两端以 1 和 4 线程复核平滑数值。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 网格平滑直接三项乘加（用户定）

Algorithm `5d7a862` 在两遍循环内直接写三项乘加，移除 `weighted()` 和零权重格点特判。有限格点继续验证边缘延拓和大权重归一化。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，两端以 1 和 4 线程复核平滑数值。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 平滑线程数交给 OpenMP（用户定）

Algorithm `69a5fe4` 移除两遍平滑的 `workers` 参数和 `smoothGrid()` 的线程数计算。两遍按整行静态分配，线程数由 OpenMP 运行时确定。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5，两端分别用 `OMP_NUM_THREADS=1` 和 `OMP_NUM_THREADS=4` 验证平滑数值。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 两遍平滑传递只读网格（用户定）

Algorithm `75e63e0` 让两遍平滑分别借用只读网格共享指针并返回同类型网格的只读份额。第一遍的结果直接成为第二遍输入，保留 OpenMP 的遍间同步。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5。常规编译检查核对两遍的输入和返回类型，Windows 平滑数值验证按 1 线程和 4 线程分别通过。FamilyCore 功率谱测试、主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 网格平滑使用 OpenMP（用户定）

Algorithm `29b4fb5` 用 OpenMP 静态分配两遍平滑的整行，保留小网格在调用线程执行和遍间同步。基础目标移除标准线程链接，使用平滑头的目标显式接入 OpenMP。

Algorithm 的 Windows/MSVC 和 Linux/GCC 公开头独立编译及测试各 5/5。Windows 平滑用例按 1 线程和 4 线程配置分别通过，Linux 可执行文件确认接入 OpenMP 并行运行库。Windows FamilyCore 功率谱测试、ChartCore 曲面图冒烟、主程序 Release 增量构建及 8 秒离屏冒烟通过，主程序标准错误与上轮一致。

## 2026-12-01 单调校验归非线性映射（用户定）

Algorithm `c3b9cf0` 将坐标表单调校验收进 `NonLinearMapping` 私有成员。常规编译测试经类型覆盖升序、降序和相等坐标，FamilyCore `93f3b93` 移除保存测试对原内部函数的调用。

Algorithm 的 Windows/MSVC、Linux/GCC 测试各 5/5。另用 GCC 编译探针确认坐标折返、非有限值和点数不足分别触发对应断言。Windows FamilyCore 的保存和功率谱测试通过。主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 映射基类提供共用插值（用户定）

Algorithm `84e1773` 将 `interpolate()` 放入 `Mapping<Derived>`，`MappingLike` 检查公开、无歧义继承及派生类提供的轴参数和整数取值。FamilyCore `232b24e` 适配缺测风速和读取计数两个保存测试映射。

Algorithm 公开头独立编译及 Windows/MSVC、Linux/GCC 测试各 5/5，覆盖三种内置映射和接口齐全但未继承基类的反例。FamilyCore 公开头、功率谱及保存测试通过。主程序 Release 增量构建及 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 单调映射收口坐标表反查（用户定）

Algorithm `de6e903` 删除接收任意数组的 `indexAtEdges`。二分反查由 `NonLinearMapping::indexAt()` 对自身已验证的单调坐标表执行。`MonotonicMappingLike` 继续约束反查接口，`LinearMapping` 和 `TableMapping` 的接口保持原样。

Algorithm 公开头独立编译及 Windows/MSVC、Linux/GCC 测试各 5/5，Windows FamilyCore 功率谱和 CDL5 Collector 测试通过。主程序 Windows Release 增量构建和 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 移除普通网格空子类（用户定）

Algorithm `f4f2d5c` 删除 `PlainGrid2D`，保留 `Grid2D` 受保护的构造和析构。平滑沿行按基类引用读数据，返回具体输入类型。ChartCore `3190ec7` 的曲面图测试使用局部夹具，FamilyCore `c3d715f` 直接使用 `PowerSpectrum` 验证对象约束。

Algorithm 的 Windows/MSVC 与 Linux/GCC 测试各 5/5。Windows FamilyCore 公开头编译通过，保存测试换用本地构建临时目录后相关测试 6/6。ChartCore 的遥测拖动用例首次失败，复跑 4/4。主程序 Windows Release 增量构建和 8 秒离屏冒烟通过，标准错误与上轮一致。

## 2026-12-01 普通网格与功率谱分层（用户定）

Algorithm `2613338` 将 `Grid2D` 收为两个映射和固定 `double` 格点，普通网格可直接构造 `PlainGrid2D`。FamilyCore `82b0d53` 的 `PowerSpectrum` 继承网格存储，并在编译期要求风速映射满足 `MappingLike` 且长度等于频率轴。平滑保留输入的具体类型。ChartCore `78f3cb5` 按二维网格接口绘图，四个采集型号已接入功率谱类型。

Algorithm 的 Windows/MSVC 和 Linux/GCC 测试各 5/5。Windows FamilyCore 相关用例 6/6、ChartCore 4/4、CDL5 4/4。CDL5 用同一实采帧回放，采集和风廓线 JSON 与改动前逐字节一致。主程序用配套本地源码完成 Windows Release 增量构建和 8 秒离屏冒烟，标准错误逐字节匹配上轮基线。证据见各库构建目录中的 `spectrum-grid-split-*` 日志和 CDL5 的 `build-1109/spectrum-grid-split-replay`。

## 2026-12-01 时间图以保留历史确定横轴（用户定）

ChartCore `aff2bee` 移除固定时间窗口。空图和单点用一个名义采样间隔，多点用最早和最新保留时刻。各官邸直接给容量，沿用原点数。激光与温控继续共用遥测组合图，横轴联动转发绝对目标和跟随设置，各图独立动画。

Windows Release 的 ChartCore CTest 4/4。角度回归验证空图、早于系统当前时刻的首帧、60 秒缺口和出环收窄。遥测验证在接收数据、缩放、拖动和复位之后各图收敛到相同横轴目标。主程序配套本地源码增量构建及 8 秒离屏冒烟通过，标准错误与基线一致。验证日志见 ChartCore `build-current/sample-time-bounds-final-*` 和主程序 `build/sample-time-bounds-*`。

## 2026-12-01 Array1D 迁入 Algorithm（用户定）

Algorithm `b7e01f0` 提供 `Grid/Array1D.h`。ChartCore `6eb0caf` 和 FamilyCore `7679015` 直接包含该头，维持静态轴、定长存储和 `shareValues()` 共用控制块。带墙钟时间的风廓线帧继续由 ChartCore 的 `DataArrays.h` 提供。

Windows/MSVC 和 Linux/GCC 的 Algorithm 各 5/5，公开头独立编译通过。Windows ChartCore 4/4，FamilyCore 的保存、进料、谱和剖面相关用例 5/5。主程序 Release 构建及 8 秒离屏冒烟通过，标准错误与基线一致。验证使用配套本地源码。

## 2026-12-01 拟合参数数组与固定边界（用户定）

Algorithm `8383c18` 将通用迭代器收为 `LeastSquaresFit<N>`。初值和结果用定长数组，逐项固定上下界在求值前执行。模型合并求值与偏导入口。高斯保留具名 `Params` 和旧预分析器，峰宽下界取 `1e-6` bin，其余系数无界。

Windows/MSVC 和 Linux/GCC 的 Algorithm 测试各 5/5，带上下界的测试模型验证初值和候选从未越界求值。Windows FamilyCore 相关 3/3、CDL5 4/4。主程序 Release 构建和 8 秒离屏冒烟通过，标准错误与基线一致。

同一份 CDL5 实采帧通过生产链回放。与原负峰宽折回策略相比，900 门中 17 门的保存径向风值有差异，其中 13 门处在显示距离范围内。6 m 通道的 1050 m 门在独立探针中贴到峰宽下界，回放风速从 −5.93 变为 +44.98 m/s，CNR 从 −15.06 变为 −78.52 dB。变化需要结合实测基准判断。证据见 Windows 的 `bounded-fit-*`、CDL5 `build-1109/bounded-fit-replay/comparison.log` 与 Linux `/tmp/lidar-least-squares.4rA8lLce`。

## 2026-11-30 拟合迭代器与高斯模型拆分（用户定）

Algorithm `2f1435d` 将 LM 迭代提入 `LeastSquaresFit.h`。模型提供算值函数并指定参与拟合的参数成员，默认使用前向差分。`GaussianFit.h` 中 `GaussFit` 保留原预分析、解析导数和峰宽调整，FamilyCore `8f58560` 更新调用方的头文件引用。

Windows/MSVC 与 Linux/GCC 的 Algorithm 各 5/5，覆盖独立直线模型和高斯样本。Windows FamilyCore 相关用例 3/3、CDL5 4/4。同一份实采帧回放的采集 JSON 和风廓线 JSON 与改动前逐字节一致。主程序 Release 增量构建和 8 秒离屏冒烟通过，标准错误与基线一致。证据见各库 `generic-fit-*` 日志与 Linux `/tmp/lidar-least-squares.4rA8lLce`。

## 2026-11-30 Grid2D 与静态轴迁入 Algorithm（用户定）

Algorithm `4f67ccc` 提供独立的 `Grid2D.h` 与 `AxisMapping.h`，保留网格的模板参数、行主序存储及行借用接口。ChartCore `42137f2` 和 FamilyCore `e8ebb79` 直接包含所需头文件。`Array1D` 和 `TimedArray1D` 继续由 ChartCore 提供。

Windows/MSVC 与 Linux/GCC 独立编译 Algorithm 的公开头，两端 CTest 各 4/4。Windows ChartCore CTest 4/4、FamilyCore 的基础、进料、谱、剖面、保存及类型相关测试 6/6。配套本地源码完成主程序 Release 增量构建和 8 秒离屏冒烟，标准错误与基线一致。默认远端固定版本留到发布时同步更新。

## 2026-11-30 CDL5 恢复线性多普勒风速（用户定）

`cdl5Device` `9a4ae63` 将风速映射恢复为线性，沿用 80 MHz 零风速参考和本机正方向，比例由 1550 nm 波长计算为 0.775 m/s/MHz。旧折返区的峰位继续按同一公式换算。四槽首门本底、频率起始 bin、CNR 和混合距离门保持。三路采集 JSON 写 `startWind` 和 `windStep`，混合距离轴仍按逐门坐标写入。页面风速显示范围保持 −90～90 m/s。

配套本地源码下，Windows/MSVC 和 Linux/GCC 的 CDL5 CTest 各 4/4，同一实采帧回放的采集和风廓线 JSON 两端逐字节一致。Linux 页面用例仅在隔离构建中降级一条既有的符号比较告警。Windows 主程序 Release 增量构建、QML 检查、8 秒离屏冒烟通过，QML 检查有类型提示。冒烟标准错误与基线逐字节一致。证据见 CDL5 的 `build-1109/linear-wind-*`、Linux `/tmp/lidar-cdl5-linear-wind.XswKTA9O` 和主程序 `build/cdl5-linear-wind-*`。

## 2026-11-30 PcapConn 改用默认删除器（用户定）

HandleCore `00d2abc` 公开 `PcapConn` 析构，由 `shared_ptr` 默认删除连接并调用 `pcap_close`。临时 `unique_ptr` 保活到连接对象构造成功，再交给 `shared_ptr`。编译期核对公开构造和析构、复制与移动禁令，以及 `StationaryObject` 分类。

Windows/MSVC 和 Linux/GCC 的 HandleCore 串口及 Pcap 联合配置各通过 CTest 11/11。分配注入覆盖连接对象、网卡标识、待发环和共享控制块，四条失败路径均释放句柄。排队回复保活原连接及随后释放的既有回归通过。主程序 Windows Release 增量构建和 8 秒离屏冒烟通过，标准错误与既有基线逐字节一致。

证据见 HandleCore `build-virtual-all/pcap-default-delete-*.log`、Linux `/tmp/lidar-pcap-default-delete.vLl3zW48` 和主程序 `build/pcap-default-delete-*`。本轮使用配套本地源码。

## 2026-11-30 Handle 派发回调捕获当前对象（用户定）

HandleCore `c4b7454` 将 `makeDispatch()` 改为无参私有成员，`run()` 每轮直接创建回调。`[this]` 仍借用当前 Handle，`connLoop` 的回调签名、同步进料及关闭等待契约保持。

Windows/MSVC 和 Linux/GCC 的 HandleCore 串口与 Pcap 联合配置各通过 CTest 11/11。主程序使用配套本地源码完成 Windows Release 增量构建，8 秒离屏冒烟通过，标准错误与既有基线逐字节一致。证据见 HandleCore `build-virtual-all/member-dispatch-*.log`、Linux `/tmp/lidar-member-dispatch.yoZYqaeB` 和主程序 `build/member-dispatch-*`。本轮仅本地提交。

## 2026-11-30 直接使用 ObjectPolicy 预析构约束（用户定）

HandleCore `7100e3c` 删除两个只绑定 `HandleBase` 的预析构 concept。Handle、DeviceCore `373e384`、FamilyCore `4a98e27` 及生命周期夹具直接传入 `HandleBase`，保留原有的成员签名、末端身份和继承要求。预析构调用顺序保持。

Windows/MSVC 和 Linux/GCC 的 HandleCore 全配置各 11/11、DeviceCore 各 16/16。Linux DeviceCore 沿用分配注入夹具的 GCC 告警降级。Windows FamilyCore 用新的临时目录与空的入口夹具目录复跑，16/16 通过。主程序 Windows Release 增量构建、生命周期 8/8、8 秒离屏冒烟通过，冒烟标准错误与既有基线逐字节一致。主程序和生命周期夹具构建仍有 Qt QML 类型登记警告。

证据见各构建目录的 `object-policy-direct-*` 日志与 Linux `/tmp/lidar-object-policy-direct.cl83Hqlz`。本轮使用配套本地源码，固定依赖留到发布更新。

## 2026-11-30 HandleCore 接续根层空预析构（用户定）

HandleCore `df5c3e0` 为 `HandleBase::PreDestruction()` 提供受保护的空实现。`Handle::PreDestruction()` 先调用 `close()` 同步停止收包，再显式调用父层。现有编译期夹具确认，实现其他纯虚接口的派生层可继承根层的空实现，且继承来的成员指针仍不会被当成本层覆写。

Windows/MSVC 与 Linux/GCC 的 HandleCore 串口和 Pcap 联合配置均通过构建及 CTest 11/11。用配套本地源码完成 Windows DeviceCore CTest 16/16 和主程序 Release 增量构建。8 秒离屏冒烟通过，标准错误与既有基线逐字节一致。证据见 HandleCore `build-virtual-all/root-predtor-*.log`、Linux `/tmp/lidar-handle-root-predtor.oGTVOotC`、DeviceCore `build-device/handle-root-predtor-*.log` 和主程序 `build/handle-root-predtor-*`。本轮仅本地提交。

## 2026-11-30 DeviceCore 回冻（用户定）

以 DeviceCore `de19e67a9e09ef0a64c188bfdb94c89ad9a870f6` 为代码基线。本轮只更新现行说明、待办和回冻记录。Windows Release 使用 MSVC、Qt 6.11.2、本地 HandleCore `cdc607c` 和 Algorithm `b87fcf3`。主程序代码为 `53895f3`，同时使用本地 FamilyCore `a4dfef5`。

- DeviceCore 从空构建目录 `build-freeze-20261130` 配置并构建，四个公开头分别独立编译，现有 CTest 16/16 通过。证据见 DeviceCore 的 `build-device/freeze-20261130-clean-*.log`。
- 主程序 Release 增量构建通过，设备与任务生命周期 CTest 8/8 通过。生命周期探针构建有 Qt QML 类型登记警告。8 秒离屏冒烟通过，标准错误 215 字节，仅含 Qt 字体目录提示，与既有基线逐字节一致。证据见主程序 `build/freeze-devicecore-20261130-*.log` 和 `build/freeze-devicecore-20261130-smoke.json`。
- 固定依赖待发布配套更新，默认远端拉取不在本轮验收范围内。本轮仅本地回冻。

## 2026-11-30 FamilyDevice 直接继承具体 Device（用户定）

DeviceCore `b1bb4da` 以 Handle、Collector 和族接口为模板参数，FamilyDevice 直接继承具体 Device 和族接口。DAQDevice 与 GMBDevice 分别实现型号转换、下单与撤单，OthFamily 仍拒收任务。FamilyCore `a4dfef5` 的编译期用例核对公共 Device、族身份、Collector 归属和左值视图。两库的新接口使用配套本地源码构建。

Windows DeviceCore 16/16、FamilyCore 16/16、镭晟 9/9、主程序生命周期 8/8 通过。主程序构建、装配 1/1、qmllint 和 8 秒离屏冒烟通过。温控串口测试曾出现 75 ms 间隔断言失败，改动前的测试程序复现了同一冷却间隔断言，当前程序随后单独连续三次通过。Linux DeviceCore 16/16、FamilyCore 专项 3/3 通过，DeviceCore 沿用分配注入夹具的单项 GCC 告警降级。

## 2026-11-30 完成消息直接交付 Collector（用户定）

DeviceCore `5d14120` 删除完成消息对运行槽的回读和提前停表。新单经 `launch()` 重新计时或停表，撤单仍即时停表。收齐后将旧状态从收包线程移交给完成消息，所属线程直接调用 `onConsume()` 和非空回调，入参隐式转换为只读 Collector 份额。

Windows Release 与 Linux GCC 的 DeviceCore 测试各 16/16 通过，核对结果身份、控制块、消费与回调次序，以及保留成品时回调捕获的释放。Linux 沿用分配注入夹具的单项告警降级。主程序生命周期 8/8，最终增量构建后复跑 device_lifecycle 与 start_replacement 2/2。主程序构建、装配、qmllint 和 8 秒离屏冒烟通过。

## 2026-11-30 Device 先清理本层再接续传输预析构（用户定）

DeviceCore `24a8a3c` 将 `HandleT::PreDestruction()` 移到 Device 预析构末尾。Device 先摘单、尝试发送停机命令、回报空结果，再调用 `dropLock()`。普通 `close()` 仍由 `AboutToRelease` 触发撤单和释锁。Handle 同步促断并等待在途收包退出。回归在传输层预析构入口核对停机命令、撤单和响铃各发生一次，锁槽为空，析构结束后再次核对次数。旧实现未通过入口断言。

Windows Release 与 Linux GCC 的 DeviceCore 测试各 16/16 通过，Linux 沿用分配注入夹具的单项告警降级。Windows 主程序生命周期回归 8/8、Release 构建、装配 1/1、qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与上轮一致。

## 2026-11-30 运行状态直接继承完成回调（用户定）

DeviceCore `369a56f`：State 直接继承 `DoneFn<CollectorT>`，运行槽持有 `shared_ptr<State>`，删除成员的 `mutable`。重试从旧状态的 DoneFn 基类复制回调。完成路径成功摘槽后，在所属线程移出回调和 Collector 指针，Collector 转为只读份额交付。

Windows Release 与 Linux GCC 的 DeviceCore 测试各 16/16 通过，覆盖撤单、看门狗重试、完成交付与回调释放。Linux 验证沿用分配注入夹具的单项告警降级。Windows 主程序 Release 构建、生命周期回归 8/8、装配 1/1、qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与上轮一致。

## 2026-11-30 运行状态持有 Collector 指针并只读交付（用户定）

DeviceCore `3be5a04`：启动与重试由具体型号的 `makeSelf()` 返回新的可写共享指针。State 持有该份额及完成回调。收包线程判齐并摘槽后，由所属线程移出 Collector 指针并转成只读份额，再交给 `onConsume()` 和完成回调。回归核对结果与工厂返回的实例地址及控制块一致，且保留结果不会延长完成回调的捕获寿命。分配探针测得启动和重试各两次分配，分别对应 Collector 和 State。

DeviceCore 在 Windows Release 与 Linux GCC 各 16/16，Windows FamilyCore 16/16 通过。Linux 分配注入夹具沿用既有的单项告警降级。主程序使用配套源码通过设备与任务生命周期 8/8、装配 1/1、qmllint 及 8 秒离屏冒烟，冒烟标准错误与上轮一致。

## 2026-11-30 恢复关闭时先回报空结果再释锁（用户定）

DeviceCore `975eaa4` 将空结果回调合回 `teardown()`。主动关闭和预析构都在该调用返回后执行 `dropLock()`。在途收包用例核对主动关闭和直接析构时，回调观察到原锁仍在，顺序为停机发送、回报空结果、发出 Released、调用旧令牌取消铃，最后促断收包。旧实现因回调前已释放设备锁而未通过该断言。

DeviceCore 在 Windows Release 和 Linux GCC 各 16/16 通过。Linux 分配注入夹具沿用既有的单项告警降级。主程序生命周期回归 8/8、Release 构建、装配回归 1/1、qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与上轮一致。

## 2026-11-30 撤单发送由 Handle 判断连接状态（用户定）

DeviceCore `7c1d360` 删除 teardown 中的 isOpen 预判。生命周期测试让模拟收包线程自然退出，确认连接已撤、运行单仍在，再连续撤单两次并析构。旧代码因缺少 Handle 的断线诊断失败；修改后只有一次断线诊断、一次空结果回报，没有实际写入。在线写失败、主动关闭、直接析构路径继续检查停机次数及回调。

Windows 和 Linux 的 DeviceCore 测试各 16/16 通过，Linux 分配注入夹具沿用单项告警降级。Windows 设备与任务生命周期 8/8、主程序 Release 构建、装配 1/1、qmllint 与 8 秒离屏冒烟通过，冒烟标准错误与上轮一致。

## 2026-11-30 云台面板定位和停机直接发令（用户定）

DeviceCore `b45e376`、FamilyCore `287c5ff`。用真实铭辰 Collector 和模拟传输逐帧核对：手动定位发送 buildStart 的命令，随后空槽撤单零发送；手动停止使用型号静态 buildStop。空原型零发送，断线、外部持锁及实际写入失败均返回 false。活动的无锁测试订单收到手动定位和停止后仍保留原回调，关闭时发送同一型号停机帧并只向原单报告一次取消。三个任务仍走原有定位与采集序列。虚拟采集卡经 DAQCollector 份额生成停机报文，解码核对其中的请求号与本次启动相同。

Windows Release 配套源码：DeviceCore 16/16、FamilyCore 16/16、铭辰 1/1、视强 3/3、虚拟云台 3/3，采集相关的虚拟卡与 CDL5 各 4/4。主程序设备与任务生命周期 8/8、装配 1/1、qmllint、8 秒离屏冒烟通过；冒烟标准错误与上一轮相同。Linux GCC 16 上 DeviceCore 16/16（分配注入夹具沿用既有的单项告警降级），FamilyCore 的基础、处理和云台 Collector 三项测试均通过。使用模拟传输，未连接实物。

## 2026-11-30 末端预析构逐项核对必需基类（用户定）

Algorithm `b87fcf3` 的两条预析构约束接受非空的基类清单。编译期正反例覆盖单基类、两个必需基类、缺少任一项、空清单、私有继承和歧义继承。设备专项用只具 DeviceBase 身份的探针、独立 Handle 和真实设备末端分别验证双基类要求。核对了 12 个生产末端：断言都在原覆写中，直接指定 HandleBase 和 DeviceBase，原清理语句和调用顺序一致。

Windows Release 使用配套本地源码。Algorithm 4/4、HandleCore 11/11、DeviceCore 16/16、FamilyCore 16/16、设备与任务生命周期 8/8、主程序装配 1/1 通过；主程序构建、qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与上轮一致。九个型号仓的独立测试合计 27/27：CDL5 4、虚拟卡 4、虚拟云台 3、铭辰 1、国实 1、国耀 1、视强 3、镭晟 9、TCM232 1。

Linux GCC 16 的 Algorithm 4/4、HandleCore 11/11、DeviceCore 16/16 通过，DeviceCore 分配注入夹具沿用既有的单项告警降级。四个独立分类头入口的 SHA256 与提交中的文件一致，仅提供该头的 HandleCore 回归 1/1 通过；独立编译也确认同时满足三个公开基类时接受、缺少中间一项时拒绝。

CDL5 的模拟 DMA 正常帧在改动前的版本也因三通道掩码 0x07 被四通道协议拒绝。按用户确认，`ecb2a86` 只修改 `tests/DmaFixture.h` 的一行，按通道数生成掩码 0x0F。用提交所对应的夹具重新构建，Linux UDP+DMA 3/3、仅 DMA 2/2 通过，Windows CDL5 4/4 通过。Linux 验证使用模拟寄存器和系统调用替身。

## 2026-11-30 集中预析构的编译期标准（用户定）

Algorithm `c18f74e` 的 `LifecycleLayer` 和 `FinalLifecycleLayer` 只依赖标准库。正反例分别覆盖根自身、正确覆写、异根、继承来的成员、参数与 noexcept 不符、非 final 和仍为抽象的 final 类型。HandleCore 固定传输根，DeviceCore 只追加设备身份；独立传输末端仍能通过传输约束并被设备约束排除。核对了包括 12 个末端官邸在内的 15 个生产覆写，移除断言后各函数内的可执行语句与改动前一致。

Windows Release 使用配套本地源码。Algorithm 4/4、HandleCore 11/11、DeviceCore 16/16、FamilyCore 16/16、生命周期 8/8、激光器 9/9、虚拟卡 Handle 1/1 通过。主程序构建、装配回归 1/1、qmllint 与 8 秒离屏冒烟通过，冒烟标准错误与上轮一致。温控串口的 75 ms 发送间隔断言两次失败，随后同一新程序连续三次通过；改动前留存的含 QML 测试程序连续五次通过。

Linux GCC 16 的 Algorithm 4/4、HandleCore 11/11、DeviceCore 16/16 通过。DeviceCore 的分配注入夹具沿用单项 `-Wdangling-pointer` 告警降级。四个独立下载入口的 SHA256 与提交中的文件一致；仅提供该分类头搭建的 HandleCore 回归 1/1，并通过了 CDL5 DMA 连接头的独立编译。

## 2026-11-30 预析构从传输层接续到设备（用户定）

HandleCore `341d9b6`、DeviceCore `7103e85`、FamilyCore `06d25f9`。编译期核对实现 HandleBase 其余纯虚函数的派生类缺少预析构钩子时仍为抽象类、继承来的成员保留原声明类型，以及普通 QObject 包装器和独立 Handle 均不满足 FinalDevice。设备回归要求本轮具体传输的预析构恰好执行一次，关闭期间撤单、锁通知、在途收包退出及成员清理的顺序与原断言一致。DAQ 回归在进入传输钩子、触发主动关闭通知之前核对单卡测试已归还设备锁且已发送恰好一次停机命令，析构返回后再次核对停机次数。补充入口断言后重新增量构建 Windows Release 测试程序，device_lifecycle 与 daq_request_lifecycle 两项均通过。

Windows Release 使用配套本地源码。HandleCore 11/11、DeviceCore 16/16、FamilyCore 16/16、设备与任务生命周期 8/8、主程序装配 1/1 通过；主程序构建、qmllint 和 8 秒离屏冒烟通过，标准错误与上一轮一致。Linux x86_64 的 HandleCore 11/11、DeviceCore 16/16 通过。DeviceCore 的验证构建沿用对 GCC 16 分配注入夹具 `-Wdangling-pointer` 的单项降级。另在隔离源码中将 Device 改回直接调用 close，设备测试按预期在传输预析构次数断言处失败。

## 2026-11-30 将析构保护纳入 StationaryObject（用户定）

Algorithm `d50e217` 的编译期正反例覆盖 protected 基类和中间层、重新公开析构的中间层、private 析构的非 final 基类，以及具有公开或私有析构的 final 末端。Windows MSVC Release 与 Linux GCC 16（警告视为错误）均通过该组断言。FamilyCore `e6cea87` 在 TaskBase 旁单独核对其例外；生命周期用例继续经基类指针在移动与采集挂起时销毁三种任务。

Windows 配套本地源码验证：Algorithm 4/4、HandleCore 11/11、DeviceCore 16/16、FamilyCore 16/16、虚拟卡 4/4、设备与任务生命周期 8/8 通过。主程序 Release 构建、装配回归 1/1、qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与上一轮逐字节一致。Linux GCC 使用配套 DMA 驱动头编译了 CDL5 的连接类型，四处独立分类头下载入口的 SHA256 均与固定提交中的文件一致。

## 2026-11-30 固定身份对象的析构权限（用户定）

设备名单与族请求只借用设备。通过这些基类直接析构现由编译器拒绝，具体设备仍可由具体所有者或 Qt 对象树销毁。任务生命周期测试保留另一种所有权：在移动或采集挂起时经 `std::unique_ptr<TaskBase>` 销毁三种任务，检查设备锁已归还。CDL5 DMA 连接由工厂安装的删除器释放。

Windows Release 使用配套本地源码。Algorithm 4/4、HandleCore 11/11、DeviceCore 16/16、FamilyCore 16/16、设备生命周期 8/8 通过。视强 3/3、镭晟 9/9、TCM232 1/1、虚拟卡 4/4、虚拟云台 3/3、国耀页面 1/1 通过。主程序增量构建、重新构建的装配测试、qmllint 和 8 秒离屏启动通过，冒烟标准错误与上一轮一致。

Linux x86_64 的 DMA 连接资源测试 1/1、BridgeCore 4/4 通过。GCC 16 严格构建在 DeviceCore 的 construction.cpp 分配注入夹具报 `-Wdangling-pointer`，改动前的同一夹具可复现。仅在本次验证构建中将这一项降为警告后，DeviceCore 16/16 通过。验证使用模拟或本地资源，未操作实体设备。

## 2026-11-29 按运行槽撤单与显式手动停机（用户定）

DeviceCore `7b3fdc0` 删除 StopReason。旧实现先在重复 stop 用例复现多发停机命令；修改后，同一运行单只发送一次 Collector 的 buildStop，只向原回调报告一次取消。空槽关闭仍会归还锁。已完成、已排队的结果仍按已有契约交付。FamilyCore `dfcc8e2` 保留云台独立手动停机，视强 `f65e9a1` 验证撤单后点动、松手发一条 Pelco 停机帧，空槽关闭的发令数保持不变。

Windows Release 配套本地源码：DeviceCore 16/16、FamilyCore 16/16、视强 3/3、镭晟 9/9、设备生命周期 8/8 通过。生命周期用例分别核对空槽族撤单、显式手动停止、活动定位单手动停止及空槽关闭的命令和回调次数。主程序增量构建、重建的装配测试 1/1、qmllint 和 8 秒离屏冒烟通过；标准错误与上一轮一致。收发验证使用模拟传输。

## 2026-11-29 视强分轴回报的重连边界（用户定）

SqafDevice `6eefe31` 在 Released 直连槽内同步重置两轴读数。模拟串口回归先复现旧实现把新水平角与旧俯仰角拼接，修复后两种到达顺序都要求本连接的两轴齐全，并验证原任务及设备锁持续有效。视强 Windows Release 独立构建与 CTest 3/3 通过。主程序使用配套源码增量构建，重建的装配测试 1/1、qmllint、8 秒离屏冒烟均通过，冒烟标准错误与上一轮一致。

## 2026-11-29 手动设备复用完整 Device，保留族拒单（用户定）

FamilyCore `3ba7cfe` 让镭晟和温控通过 `FamilyDevice<Device<HandleT, OthCollector>, OthFamily>` 进入公共设备链。OthCollector 是可默认构造的 final 类型；独立实例恒已齐，进料为空操作，启动和停止命令表为空，超时为 NoWatchdogMs。OthFamily 自身继续拒单，撤单为空操作。DeviceCore 位于原提交 `c2d3449`。

镭晟 `e1152d0` 和温控 `3e1e558` 的串口及 UDP 后端在 onStream 中处理协议回报。模拟测试验证设备已连接且持有正确令牌时，具体 Oth 原型仍被拒绝。温控在拒单和撤单后继续收到合法手动回报，完成回调次数为零，发送计数和锁保持原值。激光器持锁关闭时通过仍可用的连接发送一次关光命令。

Windows Release 使用配套本地源码。FamilyCore 16/16、镭晟 9/9、TCM232（含 QML）1/1、主程序 8/8、公开头编译、qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与上一轮一致。TCM232 有一次在串口 Handle 的 75 ms 发送间隔断言失败，单独连续复跑三次均通过。主程序首次并行重新配置失败，单独重新配置并增量构建后通过。测试使用模拟收发。

## 2026-11-29 移除 DeviceEndpoint（用户定）

DeviceCore `c2d3449` 的 Device 直接继承型号 Handle 和 DeviceBase。FamilyCore `27ee874` 的 OthDevice 直接继承型号 Handle，由 FamilyDevice<DeviceBase, OthFamily> 提供族视图。收集设备仍经 CollectingFamilyDevice 验型、接单和撤单，OthFamily 拒收任务。构造时由各自的 Handle 接收 QObject 父对象。

Windows Release 配套本地源码验证通过：DeviceCore 16/16、FamilyCore 16/16、镭晟 9/9、TCM232 1/1、主程序 8/8、设备生命周期 8/8。公开头编译、qmllint 和 8 秒离屏冒烟通过，标准错误与上一轮一致。使用模拟传输，核对了收集设备停机、释锁和空结果回调的顺序，以及激光器持锁关闭时只发送一次关光命令。

## 2026-11-29 三个设备族共用端点和族视图（用户定）

DeviceCore `b002314` 将传输、设备身份及占用读口放在 DeviceEndpoint，FamilyDevice 绑定设备实现和族接口。FamilyCore `82e84ab` 将 DAQ/GMB 的族任务交给 CollectingFamilyDevice，把 Oth 接到普通端点。公共层没有关闭信号接线。

编译期核对三个族的继承、型号 Collector 归属和左值借用。运行时通过 DAQ 族引用核对设备及传输对象身份、提交原型并接收完成结果。收集设备的在途关闭用例核对停机指令、释锁、取消铃、空结果通知和收包线程退出的顺序。镭晟及温控用例核对任务拒收、撤单不发命令、手动锁仍在；激光器持锁关闭时仍只发一次关光命令。

配套本地源码在 Windows Release 下通过 DeviceCore 16/16、FamilyCore 16/16、镭晟 9/9、TCM232 1/1、主程序 8/8、设备生命周期 8/8。公开头编译、主程序 qmllint 及 8 秒离屏冒烟通过，冒烟标准错误与上一轮一致。验证使用模拟传输。

## 2026-11-29 镭晟和温控接入 OthFamily（用户定）

FamilyCore `47911a0` 提供 OthCollector、OthFamily 和 OthDevice。镭晟 `d8d88dd` 与 TCM232 `c4ecd5b` 的串口、UDP 末端均使用这个族。族引用借出本机的 DeviceBase；连接并持有正确令牌时，镭晟测试提交非空族原型，温控测试提交空原型。两者均返回 false，紧接着撤单也保持发送次数和设备锁，完成回调次数为零。原有手动命令、收包和关闭用例通过，包括激光器在持锁关闭时发送一次关光命令。

Windows Release 使用配套本地源码：FamilyCore 16/16（含两个新增公开头的独立编译）、镭晟 9/9、温控 1/1、主程序 8/8，qmllint 和 8 秒离屏冒烟通过。温控还单独验证了关闭 QML 的后端配置。该配置的一次运行在原串口 Handle 的 75 ms 冷却间隔断言失败，单独连续复跑三次均通过。测试使用模拟传输。独立配置可用 `FETCHCONTENT_SOURCE_DIR_LIDAR_OTHFAMILY` 指向这次的 FamilyCore 工作区。

## 2026-11-29 删除 Device 的 void 特化（用户定）

`Device<H,C>` 改为直接定义的主模板。编译期用例确认具体 Collector 可以实例化，省略第二参数或显式传入 void 均不满足接口。镭晟和 TCM232 的串口及 UDP 后端直接继承型号 Handle 和 DeviceBase。两个型号的测试通过 DeviceBase 借出实际传输对象；激光器另验证占用时手工命令被拒，主动关闭仍恰好发送一次关光命令。

Windows Release 配套本地源码验证通过：DeviceCore 16/16、镭晟 9/9、TCM232 1/1、主程序 8/8；公开头编译、主程序 qmllint 和 8 秒离屏冒烟通过。冒烟标准错误与上一轮一致。串口与 UDP 行为使用模拟传输测试。

## 2026-11-29 统一 ObjectPolicy 特殊成员声明（用户定）

检查 22 个相邻仓库的已跟踪 C++ 源码。DeviceCore、HandleCore、FamilyCore 和 cdl5Device 的生产类型统一采用 Algorithm 的禁令宏。仿真卡的测试输入保留仅移动的能力；DeviceCore 的不可复制进料夹具明确为固定身份对象。新类的断言要求见[代码规范](working-agreements.md#objectpolicy-与特殊成员)。

Windows Release 下，DeviceCore 16/16、HandleCore 11/11、FamilyCore 16/16、仿真卡 Handle 1/1、主程序 8/8，qmllint 与 8 秒离屏冒烟通过。冒烟标准错误与上一轮基线一致。

Linux 使用模拟设备。当前 HandleCore 下仿真卡 1/1 通过。CDL5 DMA 使用当前和原固定 HandleCore 均构建成功，连接测试通过，采集测试均因夹具仍写三通道掩码 `0x07`、四通道协议要求 `0x0f` 而失败。改动前的代码可复现；只在隔离副本校正掩码后，两组 DMA 测试各 2/2 通过。仿真卡独立入口使用原固定 HandleCore `7ad9b38` 时，改动前后都因收发裁决类型及回调签名不兼容而编译失败。

## 2026-11-29 摘锁、Released 与旧令牌响铃的顺序（用户定）

DeviceCore `a1ee031` 的 `dropLock()` 先交换取出旧令牌，再发 `Released`，最后检查并调用旧令牌上的铃。测试在同步信号槽内从 QML 读回空闲，重复释放空槽时通知和铃各保持一次。另验证信号槽能立即取得新锁，新令牌仍在且未响；在释放信号中给原本无铃的旧令牌安装回调，当次释放也会调用它。

Windows Release 公开头编译、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8、qmllint 和 8 秒离屏冒烟通过。

## 2026-11-29 按族对象地址检查批内重复（用户定）

DeviceCore `b92a510` 直接比较请求中族对象的地址。隔离用例让两个不同的族对象返回同一设备视图，两项均可提交；再次列出同一族对象时，等待器在该项下单前拒收。查重期间 `deviceView()` 的调用次数为零。Windows Release 公开头编译、DeviceCore 16/16、主程序增量构建及 8 秒离屏冒烟通过。

## 2026-11-29 只在等待器下单时检查同批重复设备（用户定）

DeviceCore `6c092ad` 的 promise 按持锁名单试锁；同一设备重复出现时只产生一对获取和释放通知，遇到其他令牌占用时仍回滚已取得的前缀。对于持锁名单 `[A, B, C]`、请求表 `[A, B, A, C]`，等待器依次提交 A 和 B，在第二个 A 的 `begin()` 前返回失败。用例核对 C 未下单、A 和 B 的在途请求均已撤掉、协程只返回一次且各设备均已释锁。

Windows Release 公开头编译、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8、qmllint 和 8 秒离屏冒烟通过。

## 2026-11-29 单项请求接受覆盖回报（用户定）

DeviceCore `bf2a711` 通过 `SingleRequest::submit(result)` 写入本轮回报。两台设备按两种顺序完成时，先完成设备的未消费回调副本以新帧覆盖原项，旧份额释放，最终按设备顺序交付最新帧。同一个回调实例再次调用保持空操作。另一用例让该设备改报空，核对已完成项清空、整组只取消一次，并撤掉仍在等待的设备。

Windows Release 公开头编译、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8、qmllint 和 8 秒离屏冒烟通过。

## 2026-11-29 先处理设备回报，再判空恢复（用户定）

DeviceCore `a742c24` 将局部句柄判空移到 `resume()` 前。双设备用例显式传入空句柄，验证两台设备的结果仍可收齐并按提交顺序取回。Windows Release 公开头编译、DeviceCore 16/16、主程序 8/8、qmllint 和 8 秒离屏冒烟通过。

## 2026-11-29 回调取走自己的弱引用（用户定）

DeviceCore `a7bb926` 使用 `std::exchange(pending, {}).lock()` 取走回调的弱引用，并用 `const auto continuation = *std::exchange(slot, {});` 在复制句柄的语句末释放临时强引用。独立探针核对了此时等待器仍持有一份强引用，局部 `slot` 已空。Windows Release 公开头编译、DeviceCore 16/16、主程序增量构建及 8 秒离屏冒烟通过。

## 2026-11-29 恢复回调只释放自己的强引用（用户定）

DeviceCore `213b484` 的回调借用请求表，复制只读句柄值后清掉自己的弱引用并释放临时强引用。等待器的成员强引用由其析构函数释放。同一设备断开用例中，按此顺序只进入一次恢复；隔离副本将临时强引用保留到恢复返回，诊断拦住了第二次进入。生产时序的回归使用临时等待器：A 报空后析构向 B 同步撤单，B 提前复制的回调在 A 的恢复栈上迟到时也会失效。

Windows Release 公开头编译、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 和 qmllint 通过。8 秒离屏冒烟的标准错误与上一轮一致。

## 2026-11-29 只读协程句柄的首次实现（历史记录）

DeviceCore `a365566` 将共享对象改为 `const std::coroutine_handle<>`。回调复制句柄值，清掉自己的弱引用并释放临时强引用。整组结束时先释放等待器的最后一份强引用，再用局部句柄恢复；部分完成时保留等待器的份额，其他设备继续回报。

用例让 A 报空，在 A 的恢复调用尚未返回、等待器仍存活时触发 B 的首次回报，验证 B 未写入旧请求表，协程只返回一次。两个隔离副本分别保留临时强引用和等待器的强引用，均命中同伴回报写入旧表的断言。Windows Release 公开头编译、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 和 qmllint 通过，8 秒离屏冒烟与既有标准错误基线一致。

## 2026-11-29 DeviceCore 与 HandleCore 头文件的对象分类（用户定）

DeviceCore `e10b111` 补查 `RunBase.h`、`DeviceBase.h`、`FamilyBase.h` 中的 8 个类型及特化。双参数设备、私有运行状态与族模板设备在文件末尾的构造函数定义中按实际型号检查。HandleCore `a3d3b99` 覆盖 6 个公开头的 44 个类及结构体，以及测试头中的 7 个夹具类型。非公开析构的连接检查能否通过 `new` 复制或移动构造、能否赋值及从外部析构；协议 Header 和 Packet 检查抽象接口，具体 View、Holder 检查值语义。

Windows/MSVC 与 Linux x86_64/GCC 16.2.1 两端，HandleCore 的 core、serial、pcap、all 配置分别通过 3/3、7/7、7/7、11/11，DeviceCore 均通过 16/16。Linux 在原有严格警告选项下独立编译了两个库的全部 17 份公开头和测试头。两处协程测试在构造可选尾项的名单前预留容量，解决 GCC 对测试夹具的数组越界警告。隔离副本中允许复制 PcapConn、限制 SerialPortInfo 赋值的反例，分别被各自文件末尾的断言拒绝。

Windows 本地另核对两库与 Algorithm 的两种加载顺序；主程序和设备生命周期各 8/8、qmllint、8 秒离屏冒烟通过。标准错误与原 215 字节基线一致。这些验证使用模拟传输。

## 2026-11-29 协程头末尾的对象分类断言（用户定）

DeviceCore `8e0b81a` 在 `DeviceCoro.h` 末尾对六类使用共享 `ObjectPolicy.h` 做静态断言。独立构建取得固定提交的单个头文件并校验 SHA256。另验证 DeviceCore 与 Algorithm 的两种加载顺序，每种均编译了两种头文件包含顺序。隔离副本中把请求的设备绑定改回裸引用后，`Request` 和 `SingleRequest` 均在文件末尾的 `ValueObject` 断言处编译失败。

Windows Release 单头编译、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 和 qmllint 通过。8 秒离屏冒烟的标准错误与上一轮一致。

## 2026-11-29 单项请求转交撤单（用户定）

DeviceCore `ac51d62` 增加 `SingleRequest::stop(lock) const`。析构复位续体后通过每个保留的请求向它绑定的设备传递原令牌。Windows Release 公开头编译、DeviceCore 16/16 和主程序增量构建通过；8 秒离屏冒烟的标准错误与上一轮一致。

## 2026-11-29 等待器析构统一复位和促停（用户定）

DeviceCore `4e17de5` 的 `await_resume()` 只判齐并返回结果。测试分别检查取结果和销毁等待器两个时点：成功交付原表后，各设备的 `stop()` 调用数始终为零；拒收或取消时，取回空结果尚未促停，析构才对原名单逐台调用一次。另直接销毁挂起的等待器，核对同步空回报及其后的迟到回报均无法再次恢复协程。提交抛错的用例仍覆盖析构撤单。

Windows Release 增量构建、公开头编译、qmllint、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。8 秒离屏冒烟的标准错误与上一轮一致。

## 2026-11-29 DeviceCoro.h 对象分类（用户定）

DeviceCore `66064ff` 将 `DeviceCoro`、`promise_type`、`RunAwaiter` 定为 `StationaryObject`，将两个请求类型和 `std::coroutine_traits` 特化定为 `ValueObject`。独立测试检查构造和赋值能力，验证请求赋值后原型和设备绑定一起更新，由新设备接单。设备生命周期目标通过共享的 `ObjectPolicy.h` 对全部六类做编译期断言，覆盖 DAQ、GMB 实例及多原型请求。

Windows Release 增量构建、公开头编译、qmllint、DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。8 秒离屏冒烟的标准错误与上一轮一致。

## 2026-11-29 成功返回时移交请求表存储（用户定）

DeviceCore `7232f16` 在全名单撤单并确认收齐后执行 `return std::move(requests_);`。用例核对结果的 `data()` 与提交前相同，也核对设备身份、完成帧和提交顺序。成功后等待器析构时，每台设备的 `stop()` 计数仍为一次。拒收或取消时返回空结果，原名单在析构时再次撤单。

Windows Release 增量构建、公开头编译和主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。8 秒离屏冒烟的标准错误与上一轮一致。

## 2026-11-29 等待器返回完整请求表（用户定）

DeviceCore `20cd8e7` 的 `await_resume()` 在整批收齐后直接按值返回 `Requests`，原表保留供析构撤单。测试核对两种回报顺序下每项的设备引用、只读完成帧及提交顺序，还将上一轮返回表直接作为下一轮原型表，验证新一轮须独立收齐。FamilyCore `880555f` 适配云台实测位形读取。设备生命周期用例用实际消费的帧核对单卡和多卡结果。

Windows Release 增量构建、公开头编译和主程序 qmllint 通过。DeviceCore 16/16、FamilyCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序离屏运行 8 秒，标准错误与上一轮一致。

## 2026-11-29 单项请求负责判齐（用户定）

DeviceCore `b3249a0` 将判齐读口放在 `SingleRequest::settled() const`。重复回报检查直接读取本项状态，两处整批检查都向 `std::ranges::all_of` 传入同一成员函数。Windows Release 公开头编译、DeviceCore 16/16、主程序 8/8 和 qmllint 通过；主程序离屏运行 8 秒，标准错误与上一轮一致。

## 2026-11-29 单项请求负责下单（用户定）

DeviceCore `4e62abc` 在 `Request` 后定义 `SingleRequest<FamilyT>`。它的 `begin(done, lock)` 移出唯一的原型，将完成回调和本轮令牌交给设备，直接返回接单结果。编译期断言检查请求表元素的实际类型、继承关系、聚合初始化和数组迭代能力。FamilyCore `b758a04` 将单卡测试、云台定位及多卡采集统一到该请求类型。

Windows Release 增量构建、公开头编译和主程序 qmllint 通过。DeviceCore 16/16、FamilyCore 16/16、设备生命周期 8/8、主程序 8/8 通过。FamilyCore 的增量配置用例首次运行发现测试副本里留有上轮生成的标记头，清理该副本文件后完整重跑通过。8 秒离屏冒烟的标准错误与上一轮一致。

## 2026-11-28 临时等待器直接遍历请求表（用户定）

DeviceCore `e6ea479`。同一设备、同一令牌连续执行两条独立的 `co_await` 语句，第一单结束时已收到两次 `stop()` 调用。第二单接收期间再送达第一单的旧回调，两单仍各恢复一次，结果与对应订单一致。部分拒收的设备集成用例记录传输层发令次数：A 已运行、B 拒收，两次全名单撤单后 A 仅发一条停机命令，B 没有发令，整组只返回一次。

Windows Release 增量构建、公开头编译、主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序离屏运行 8 秒，标准错误与 215 字节基线一致。

## 2026-11-28 等待结束时对全名单撤单（用户定）

DeviceCore `47ccb7f` 删除 `submitted_`。库内探针核对全员完成、后项拒收和提交抛错时，每台列入请求表的设备都收到一次 `stop(lock_)`。收尾先使回调失效，设备同步回报空结果时不会再次恢复。云台族集成用例核对空闲时连续撤单两次都没有发令，手动停止和随后断连各发一次停机命令。

Windows Release 增量构建、公开头编译和主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序离屏运行 8 秒，标准错误与原有 215 字节基线逐字节一致。

## 2026-11-28 全员接单并装好取消铃后移交续体（用户定）

DeviceCore `98b31dc`。测试让 A 的完成通知在 B 接单期间排队。`await_suspend()` 返回后，全员接单时能按 A、B 的顺序取回结果。B 明确拒收时，排队回报未写入请求表，取结果时只撤掉 A。另一用例让 B 装入请求后抛出异常，核对异常类型和来源，析构前 A、B 都仍有在途请求，析构后各撤单一次。两条失败路径均未触碰末尾设备。

Windows Release 增量构建、DeviceCore 公开头编译和主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序离屏运行 8 秒，标准错误与上一轮 215 字节基线一致。

## 2026-11-28 拒收直接返回，取结果前关闭本轮回调（用户定）

DeviceCore `6016bb9`。A 接单、B 拒收、C 带上轮成品时，整组返回空结果，A 撤单一次，C 未收到订单。另一用例在续体仍有效时直接进入 `await_resume()`，设备在 `stop()` 中同步回报空结果，测试协程保持挂起。随后到达的成功回报也未写回，析构后撤单次数仍为一次。

Windows Release 增量构建、DeviceCore 公开头编译和主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。8 秒离屏冒烟标准错误与上一轮 215 字节基线一致。

## 2026-11-28 区分批量下单拒收和异常时的撤单时点（用户定）

DeviceCore `1dc7a6e`。第一台接单、第二台返回 `false` 时，`await_resume()` 对整批设备各撤单一次。第二台抛出异常时，测试从 `await_suspend()` 收到带有第二台设备身份的原类型异常，第三台没有收到订单。此时第一台仍有待处理请求，等待器析构后该请求已撤销，撤单次数为一次。

Windows Release 增量构建、DeviceCore 公开头编译和主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。8 秒离屏冒烟的标准错误为 215 字节，SHA-256 与上一轮基线一致。

## 2026-11-28 启动和看门狗重试共用一次运行状态分配（用户定）

DeviceCore `c9a4dca`。CDL5、HFNL、国耀 LidarQ（两规格）、铭辰、视强、虚拟采集卡和虚拟云台使用同一构造契约。对同一设备探针，从型号开始创建尝试计到启动命令构造入口，使用空完成回调并触发真实看门狗。以 `b9eda42` 的 DeviceBase.h 编译探针，首建和重试各测到 2 次分配；当前实现均为 1 次。另一条交付断言保留完成帧，确认回调已执行且捕获的最后一份资源已释放。

Windows Release 增量联编、公开头编译、主程序 qmllint 通过。DeviceCore 16/16、FamilyCore 16/16、设备生命周期 8/8、主程序 8/8 通过。FamilyCore 的旧构建目录先改用配套本地 ChartCore；首轮测试有两项入口夹具残留，两项文件测试缺可写临时目录。使用干净夹具与可写临时目录后整套通过。8 秒离屏冒烟的标准错误与上一轮 215 字节基线逐字节一致。

## 2026-11-28 全员接单才置位续体，恢复前复位（用户定）

DeviceCore `b9eda42`。在第二台设备的提交过程中触发第一台的成功和空回报，全员接单后第一台仍能交付自己的结果。第二台拒收时，取回空结果之前没有发出撤单；`await_resume()` 对全名单各撤一次，包括携带旧成品的未提交设备。同步回报和随后的析构均未重复撤单。提交抛错时也验证了异常传播与名单清理。

Windows Release 增量构建、公开头编译、主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。8 秒离屏冒烟的标准错误与上一轮 215 字节基线一致。

## 2026-11-28 已完成的 Collector 可作为下一轮原型（用户定）

DeviceCore `ae68163`。直接用上一轮完成帧调用 `start()` 后，新实例沿用原配置，收到新数据才交付，旧帧仍保留原值。两台设备均用旧成品再次提交，以及一台用普通原型、另一台用旧成品时，都等到本轮两台分别回报，按下单顺序交付。

Windows Release 增量构建、DeviceCore 公开头编译及主程序 qmllint 通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。8 秒离屏冒烟的标准错误与上一轮 215 字节基线逐字节一致。

## 2026-11-28 等待器用单张请求表按 settled() 判满（用户定）

DeviceCore `c9475e5`。上一轮完成帧作为单台原型再次提交时，设备拒收且启动次数不增加。A 持有效原型、B 持上一轮完成帧时，A 先启动，B 拒收，A 撤单一次，整组返回空结果，两台设备均已释锁。双设备回归同时覆盖两种交付顺序、完成设备重复报空、未完成设备首次报空，以及迟到回报。

Windows Release 构建和公开头编译通过。DeviceCore 16/16、FamilyCore 模块冒烟及处理契约 2/2、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 通过，8 秒离屏冒烟标准错误与 215 字节基线一致。

## 2026-11-28 请求数组只读访问族原型（用户定）

DeviceCore `27676ee`、FamilyCore `37676ee`。编译期核对了一项和四项请求的只读数组类型，批量提交用例直接传入从创建起即为 const 的原型。设备生命周期专项覆盖单卡的保存设置与多卡逐束使用的实测朝向、会话和同步位。

Windows Release 增量构建及公开头编译通过。DeviceCore 16 项、设备生命周期 8 项、主程序 8 项全部通过。FamilyCore 首轮通过 14/17，两项保存用例换用可写临时目录通过，增量入口用例在干净的测试目录复跑通过。主程序 qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与 215 字节基线相同。

## 2026-11-28 等待器持有请求表，回调弱引用协程句柄（用户定）

DeviceCore `2b67ff1`。在旧回报同步恢复协程期间，测试在原地址创建并挂起下一轮等待器，再分别用旧回调报告成功与空结果。新一轮只接收自己的结果，旧协程只恢复一次，设备撤单次数为零。

Windows Release 增量构建和公开头编译通过。DeviceCore 16/16、FamilyCore 模块冒烟 1/1、设备生命周期专项 8/8、主程序 8/8 通过。主程序 qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与 215 字节基线一致。

## 2026-11-28 等待器由一个 Cell 保存本轮数据（用户定）

DeviceCore `af5ef6e`。全员接单后，双设备测试核对各原型只有槽内一份；A 回报后，等待器各持一份 A 的结果与 B 的原型。Windows Release 下，单台、双台等待器构造均只为共享 Cell 分配一次，该次分配失败时资源和锁均正确释放。

DeviceCore 16/16、FamilyCore 模块冒烟 1/1、设备生命周期专项选取的 6/6、主程序 8/8 通过。公开头编译、主程序 qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与 215 字节基线逐字节相同。

## 2026-11-28 等待器整表接管请求（用户定）

DeviceCore `5745fcd`。Windows Release 下，将已准备好的单台、双台请求表移动给等待器，构造区间均测得零次分配。公开头编译通过，DeviceCore 16/16、FamilyCore 模块冒烟 1/1、主程序设备生命周期专项选取的 6 项通过，覆盖任务顺序、多卡下单及拒收后的撤单。

## 2026-11-28 等待器共用协程句柄（用户定）

DeviceCore `52888e0`。设备回报同时写入原槽和返回列表，列表内已有结果时忽略该台的重复回报。整组在恢复协程前取回请求表。现有双设备用例覆盖提前复制的回调、空回报结束整组、后项拒收及同步撤销未完成项。

Windows Release 增量构建通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 通过，8 秒离屏冒烟的标准错误与上轮 215 字节基线逐字节一致。

## 2026-11-28 单台设备原位回报结果（用户定）

DeviceCore `e2fb165`、FamilyCore `52dbdf3`。双设备用例在两台接单后核对原型仍存活。A 回报后只释放 A 的原型，B 的原型继续等待。B 正常回报时整组按下单顺序返回；先取消时，B 的迟到回报无法替换其原型，等待器销毁后释放该份额。

Windows Release 构建通过。DeviceCore 16/16、FamilyCore 17/17、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 和 8 秒离屏冒烟通过，215 字节标准错误与上一轮一致。

## 2026-11-28 请求按聚合顺序初始化（用户定）

DeviceCore `7958433`、FamilyCore `03e89e6`。编译期断言确认 `Request` 是聚合类型。单卡测试、任务选卡、云台定位和生命周期探针均按 `{{prototype}, device}` 构造请求。多卡用例按原顺序核对各设备收到的原型和返回的结果。

Windows Release 构建和公开头编译通过。DeviceCore 16/16、FamilyCore 17/17、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 和 8 秒离屏冒烟通过，标准错误与上一轮的 215 字节基线一致。

## 2026-11-28 Request 继承族原型数组（用户定）

DeviceCore `2ac86c0`、FamilyCore `08faf69`。编译期验证一槽和四槽请求都公开继承对应的族原型数组。等待器、单卡测试和任务采集通过 `front()` 取原型，继续用 `device` 标识接单设备。

Windows Release 构建和公开头编译通过。DeviceCore 16/16、FamilyCore 17/17、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 和 8 秒离屏冒烟通过，标准错误与上一轮的 215 字节基线逐字节一致。

## 2026-11-28 Cell 继承结果向量（用户定）

DeviceCore `6256458`。结果槽整表换入、换回，`Cell` 只声明只读续体。新增用例让两台设备都处于等待状态，析构撤 A 时同步报空并换回整张表，随后 B 也恰好撤单一次。

Windows Release 构建通过，DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 通过，8 秒离屏冒烟的 215 字节标准错误与上一轮一致。

## 2026-11-28 每台设备只接受首次回报（用户定）

DeviceCore `fe8f7b3`。A 成功后由同一回调再报空的用例在旧实现触发了 B 的撤单。修改后 A 的重复通知被忽略，B 成功时仍按提交顺序交付两台的首次结果。真实协程用例也覆盖了提前复制的完成回调；首次失败、单独归还设备锁和同步撤单仍能结束整组一次。

Windows Release 增量构建通过，DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 通过，离屏运行 8 秒，215 字节标准错误与上一轮基线一致。

## 2026-11-28 等待器恢复 Cell 与 makeResume（用户定）

DeviceCore `4db41cd`。库内回归覆盖两台设备先后交付、空回报结束整组、同步撤单与跨轮迟到回调，以及外部保留完成回调时的结果释放。Windows Release 增量构建通过，DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 通过，离屏运行 8 秒，215 字节标准错误与上一轮基线一致。

## 2026-11-28 用只读共享指针提交原型（用户定）

DeviceCore `3648fb2`、FamilyCore `7ab9e48`、cdl5Device `c3eab44`。已连接且持锁的设备在运行期间直接收到空原型时，`start()` 返回 false，原采集仍完成一次。云台通过 `begin()` 接受同型号原型后，调用方释放最后一份原型即可观测到原型销毁，本次运行仍可正常撤单。多卡验证覆盖后项传空或传入其他型号，均观测到 A 启动后撤单、B 未启动。

Windows Release 增量构建通过。DeviceCore 16/16、FamilyCore 17/17、CDL5 4/4、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 通过，离屏运行 8 秒，215 字节标准错误与基线一致。独立绘图原型的下单调用已适配，本轮未复测该历史目标。

## 2026-11-28 设备按顺序验收原型指针（用户定）

DeviceCore `edf07f1`、FamilyCore `7c6a55a`、cdl5Device `abfb1e8`。两台已连接设备均取得本轮锁。B 分别收到空原型和另一型号的原型，发出拒收日志时均已观测到 A 启动一次、尚未停机。返回后 A 停机一次，B 启动零次，协程只交付一次空结果，两台均已释锁。空请求表另有独立回归。

Windows Release 增量构建及 DeviceCore 公开头独立编译通过。DeviceCore 16/16、FamilyCore 17/17、CDL5 4/4、设备生命周期 8/8、主程序 8/8 通过。主程序 qmllint 通过，离屏运行 8 秒，标准错误与 215 字节基线一致。

独立绘图原型 `sim_surface_probe` 的下单调用已同步。该目标单独构建仍失败，原型沿用了 `GMBDeviceBase`、四参数 `prepareSurface` 和 `WindField.h` 等旧接口。

## 2026-11-28 单设备也按请求表提交（用户定）

DeviceCore `6e36ba4` 删除单请求构造，编译期验证等待器接受请求表并拒绝单个请求。FamilyCore `5196cc3` 将云台定位和单卡采集接入同一个列表入口。

Windows Release 增量构建、DeviceCore 公开头独立编译通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。FamilyCore 首轮通过 14/17，增量入口测试在新的夹具目录通过，JSON 和保存测试在可写临时目录复跑通过。主程序 qmllint 通过，离屏运行 8 秒，标准错误与 215 字节基线一致。

## 2026-11-28 合并设备等待器（用户定）

DeviceCore 本地提交 `f10e585`。原基类探针迁入库内，使用 RunAwaiter 和设备接收的真实完成回调，覆盖整组接受、部分拒收、等待器销毁后保留回调及结果份额释放。

Windows Release 增量构建和 DeviceCore 公开头独立编译通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 全部通过，主程序 qmllint 通过。离屏启动 8 秒，标准错误与 215 字节基线逐字节一致。

## 2026-11-28 移除 promise 的 held 读口（用户定）

DeviceCore 本地提交 `b0c862a`。删除 `promise_type::held()` 及其类型断言。Windows Release 增量构建和 DeviceCore 公开头独立编译通过，DeviceCore 测试 16/16。主程序使用本地 DeviceCore 增量构建，测试 8/8，离屏启动 8 秒的标准错误与 215 字节基线一致。

## 2026-11-28 设备归还锁时调用取消回调（用户定）

DeviceCore 本地提交 `1ef8c3e`。双设备回归确认 B、A 按顺序各响一次，promise 取走令牌后逐台归还。联调从设备入口归还仍装有旧回调的令牌，核对迟到通知和重复归还后协程返回次数仍为一次。

Windows Release 增量构建和 DeviceCore 公开头独立编译通过。DeviceCore 16/16、设备生命周期 8/8、主程序测试通过。主程序 qmllint 通过，离屏启动 8 秒，标准错误逐字节匹配 215 字节基线。

## 2026-11-28 锁回调重复通知与单次恢复（用户定）

DeviceCore 本地提交 `0ffea9a`。两台设备先后归还同一令牌，同一已安装回调收到两次通知，分配故障注入期间没有内存分配。替换回调时释放旧捕获，清除后的空回调可正常归还锁。断开设备触发协程同步取消，核对只恢复一次、只撤单一次，释放通知中取得的同名新令牌保留到它自己的归还。编译期核对只读令牌无法安装回调，外部无法直接调用令牌。

Windows Release 使用配套本地源码，公开头独立编译通过。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过，主程序 QML 静态检查通过。离屏启动 8 秒，标准错误与 215 字节基线一致。

## 2026-11-28 多设备首个结果与迟到回调（用户定）

DeviceCore 本地提交 `042fe81`。两种到达顺序都验证了首台重复回报时保留原份额、继续等待另一台。保持等待器存活，分别验证成功后的锁取消与空回报后的迟到成功都保留先交付的结果。联调夹具还核对拒绝挂起时立即释放迟到数据、等待器销毁后回调无法保活结果。

Windows Release 使用配套本地源码，DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。主程序 QML 静态检查通过，8 秒离屏冒烟标准错误与 215 字节基线一致。

## 2026-11-28 设备和协程统一经 dropLock 归还锁（用户定）

DeviceCore 本地提交 `a7f2a60` 将响铃收为私有。两台设备共用一枚任务令牌时，分别从普通归还、主动断开、协程析构触发，核对同一次等待只恢复一次，每台设备各发一次 `Released`。重复收尾及迟到结果都不增加次数。另验等待器撤单时同步回报空结果，以及回调换上同名新锁时只摘原锁。

Windows Release 使用本地配套源码。DeviceCore 16/16、设备生命周期 8/8、主程序 8/8 通过。七个相关头文件独立编译、主程序 QML 静态检查通过。主程序离屏运行 8 秒，标准错误与原有 215 字节基线逐字节一致。

## 2026-11-28 取消等待与设备摘锁分离（用户定）

Windows Release 下 DeviceCore 通过 16/16，设备生命周期专项通过 8/8，主程序通过 8/8。七个相关头文件分别编译通过，主程序 QML 静态检查通过。离屏启动 8 秒，标准错误与原有的 215 字节基线逐字节一致。

两种 Device 的主动关闭和直接析构均验证了响铃时原锁仍在，随后只发一次 Released。另用同名的两个令牌验证取消回调中归还旧锁并取得新锁后，关闭收尾保留新锁。正常归还和部分试锁失败回滚均保留已安装的铃。主程序集成用例验证两台设备共用令牌时归还一台的锁不会取消，关闭另一台时恰好响铃一次。

## 2026-11-27 型号 Collector 原型、下单快照与分包分配（用户定）

Windows Release 使用配套本地源码。DeviceCore 16/16、FamilyCore 17/17、七个型号库合计 16/16、三个扫描任务各 1/1、设备生命周期 8/8、主程序 8/8、仿真版 11/11。七个头文件分别编译通过。全工程 qmllint 返回 0，46 条不同的 QML 警告均能在此前的检查记录中按文件、位置和内容匹配。

- 在真实 Device 运行槽上，提交后把原型的会话改为下一束，等看门狗实际重发后才允许收包。回调拿到本次会话的只读实例，原型仍未进料。同型号互用、跨型号拒收和多卡结果顺序也在回归中核对。
- CDL5 对 1,843,232 字节整帧数组计数。创建原型、创建尝试和重试以及连续坏包均为零次分配；首个有效包分配一次，收齐 1,801 个分包始终为一次。仿真卡按本次尝试的请求号验证回帧。
- 主程序离屏运行 8 秒，标准错误与原有 215 字节基线逐字节一致。

## 2026-11-27 多卡等待器按项接收设备和参数（用户定）

三个任务使用启动预检时建立的请求表。等待器测试交错加锁顺序、下单顺序与完成顺序，核对每项实参和结果归属。生命周期测试覆盖第二项缺少参数时零下单、跨设备占用拒收、部分完成后取消和三个任务的双卡逐束采集。提交时可直接移入准备好的请求表，构造测试核对接管、拒收与销毁期间的参数复制次数。

Windows Release 使用本地配套源码构建。DeviceCore 16/16、FamilyCore 17/17，三个任务各 1/1，设备生命周期 8/8、主程序 8/8、仿真版 11/11。七个相关头文件独立编译和 qmllint 通过。主程序离屏启动 8 秒，标准错误与原有 215 字节基线逐字节一致。

## 2026-11-27 型号预参与下单实参（用户定）

采集处理用同型号另一台设备签发的预参跑完四束，每次提交后立即清空草稿，核对完成帧的会话、同步位和反演结果。云台用铭辰参数启动定位，再提交同族仿真型号参数，验证拒收后仍能撤销原定位。现有定位、重试、整组取消和异步保存用例均通过。

Windows Release 的 DeviceCore 16/16、FamilyCore 17/17、七个型号库 16/16、三个任务库 3/3。主程序 8/8、设备生命周期 8/8、仿真版 11/11。主程序清理后重新构建，无 MSVC 编译或链接警告。七个头文件独立编译和 qmllint 通过。8 秒离屏启动的标准错误与原有 215 字节基线逐字节一致。后端边界专项独立构建原先未传递 `ChartCore/include`，找不到 `DataArrays.h`；在此次验证的编译环境补入该路径后通过 1/1。

## 2026-11-27 协程按族引用派发任务（用户定）

任务入口从同一次选择生成 promise 的持锁名单，同时把云台族引用和按选择顺序排列的采集卡族引用交给业务协程。编译期检查覆盖单台错族、批量错族以及将设备基类传给等待器。运行时让试锁顺序与下单顺序不同，另锁一台其他族设备，核对提交对象、参数、返回份额顺序和释锁；部分完成、拒收、取消及迟到回调由现有回归覆盖。

Windows Release 构建通过。DeviceCore 16/16、FamilyCore 17/17，单轴、环形和蛇形任务各 1/1，设备生命周期 8/8、主程序 8/8。七个头文件独立编译及 qmllint 通过，8 秒离屏冒烟的标准错误与 215 字节基线一致。

## 2026-11-27 等待器按提交顺序返回 Collector 份额（用户定）

DeviceCore 验证了两台设备按提交顺序或逆序回报时，返回的两份 Collector 均与各设备交付的原对象一致。取回结果并销毁等待器后，两台已完成设备的撤单次数均为零。部分完成后取消、拒收及迟到回调沿用原回归。任务时序用例以带安装标定的云台完成定位，核对采集卡收到的世界角。

Windows Release 验证通过。DeviceCore 16/16、FamilyCore 17/17、设备生命周期 8/8、主程序 8/8。主程序清理后完整构建无编译警告，七个头文件独立编译无警告，qmllint 通过。8 秒离屏启动冒烟的标准错误与 215 字节基线一致。

## 2026-11-27 协程启动后同步结束即清槽（用户定）

设备协程对外只提供 `done()`。生命周期探针连续两次启动获锁后正常返回的任务，核对每次 `start()` 返回 false、帧内令牌的弱引用过期、设备释锁且任务空闲。单卡和任务另覆盖试锁失败时零下单，单卡挂起期间重复启动仍只有原请求。

Windows Release 验证通过，DeviceCore 16/16、FamilyCore 17/17、设备生命周期 8/8、主程序 8/8。FamilyCore 增量入口用例首次拾取了上次生成的差异样本，移开该文件后全套通过。主程序清理后整编零编译警告，七个头文件独立编译通过。QML 类型注册并行构建首次失败，串行执行 `LiDAR_DataACQ_qmllint` 通过。8 秒离屏冒烟的标准错误与 215 字节基线一致。

## 2026-11-27 DeviceCoro 成员协程的按值形参约束（用户定）

DeviceCore 在 `std::coroutine_traits` 中分别检查锁和设备名单的声明类型。编译两组真实成员协程，验证普通名单与 const 名单按值均可用，后续业务形参仍可用引用。锁和名单各有四种引用反例，分别要求编译失败且编译器指出对应形参。

Windows Release 验证通过，DeviceCore 16/16、设备生命周期 8/8、主程序 8/8。主程序清理后整编通过，七个头文件独立编译无警告，qmllint 通过。8 秒离屏冒烟的标准错误逐字节匹配 215 字节基线。

## 2026-11-27 协程显式传递等待器的锁和设备名单（用户定）

单轴、环形、蛇形及单卡测试从协程形参传入锁和原设备名单。等待器在构造时按族和顺序匹配，提交时将已匹配设备移入账本，通过标准无类型句柄恢复。DeviceCore 回归以 `std::noop_coroutine()` 提交两台设备，在来源名单销毁后核对下单顺序与结果。另在 promise 析构时观察原设备依次释放。

Windows Release 下 DeviceCore 6/6、FamilyCore 17/17、三个任务各 1/1、设备生命周期 8/8、仿真版 11/11、主程序 8/8 通过。主程序清理后整编、七个头文件独立编译与 qmllint 通过，8 秒离屏冒烟的标准错误与 215 字节基线一致。

## 2026-11-27 promise 独立持有设备名单（用户定）

promise 把试锁时的设备引用复制到自己的只读名单。回归在原名单从 B、A 改选为 C 并离开作用域后，验证 promise 仍持有 B、A 的锁和原顺序，析构释放两台原设备，C 的锁通知次数保持原值。

Windows Release 独立构建与 CTest 通过，DeviceCore 6/6、FamilyCore 17/17、设备生命周期 8/8、主程序 8/8。主程序清理后整编、七个头文件独立编译和 qmllint 通过。8 秒离屏冒烟的标准错误与 215 字节基线一致。

## 2026-11-27 协程直接读取按值设备名单（用户定）

三个任务和生命周期探针直接读取帧内名单。DeviceCore 回归核对构造函数所借名单与传入对象地址相同，并在实际协程挂起期间把调用方的名单改选为另一台设备，核对本帧按原顺序交付结果、释放原设备。单设备探针使用临时名单启动，在异步完成后再用帧内形参核对设备身份。

Windows Release 下 DeviceCore 6/6、FamilyCore 17/17、三个任务库各 1/1、设备生命周期 8/8、仿真版 11/11、主程序 8/8 通过。主程序清理后整编、七个头文件独立编译、qmllint 通过。8 秒离屏冒烟的标准错误与 215 字节基线一致。

## 2026-11-27 promise 按引用接收帧内锁参数（用户定）

设备已被另一令牌占用时，试锁先归还已取得的前缀，再清空帧内锁形参。保留已结束的拒锁帧期间，测试核对调用方的左值仍独持原令牌，业务和提交次数均为零。释放占用后，以同一令牌重试成功。另覆盖获锁成功而首笔请求同步拒收，两种帧均已结束，各自的 `accepted()` 仍准确。

Windows Release 下 DeviceCore 6/6、FamilyCore 17/17、三个任务库各 1/1、设备生命周期 8/8、仿真版 11/11、主程序 8/8 通过。主程序清理后整编、七个头文件独立编译及 qmllint 通过。离屏运行 8 秒，标准错误与既有 215 字节基线逐字节一致。

## 2026-11-27 协程即时启动并从 promise 取得令牌和设备（用户定）

整组试锁成功时，业务首句同步取得本帧的令牌和名单。单卡的首笔请求在协程调用返回前已提交。名单重复或中途拒锁时，入口后的执行次数与下单次数均为零；锁已取得而首笔业务同步拒收时，准入仍为成功，帧已结束并释放锁。生命周期专项通过任务争锁、部分拒收的撤单、取消及迟到回调验证。

Windows Release 下 DeviceCore 6/6、FamilyCore 17/17、三个任务库各 1/1、设备生命周期 8/8、仿真版 11/11、主程序 8/8 通过。主程序清理后整编通过，MSVC 无编译警告；七个相关头文件独立编译及主程序 qmllint 通过。首次离屏冒烟显式设置了系统字体目录，标准错误与旧基线不同；使用基线的默认字体目录重跑，程序持续运行 8 秒，标准错误与既有 215 字节逐字节一致。

## 2026-11-27 名单逐项查重与试锁（用户定）

名单 `[A, B, A, C]` 在第三项被拒。A、B 各收到一次 Acquired 和一次 Released，构造返回时都已释锁。C 原先持有同一令牌，失败帧销毁后仍保有原锁。重复启动调用均返回 false，业务体、下单和撤单次数为零。

Windows Release 下 DeviceCore 6/6、设备生命周期专项 8/8、主程序 8/8 通过。主程序干净整编、单头编译、qmllint 和 8 秒离屏冒烟通过，冒烟标准错误与原有 215 字节基线一致。

## 2026-11-27 等待器从 promise 取设备（用户定）

设备名单读口和挂起钩子已统一为 `const DeviceList&`，编译期断言核对读口的返回类型。此次调整后，Windows Release 下 DeviceCore 6/6、设备生命周期专项 8/8 通过。主程序增量构建和 8 秒离屏冒烟通过，标准错误与既有 215 字节基线一致。

Windows/MSVC Release 验证中，名单 `[A, B, A]` 在首次试锁前被拒，两个设备的锁通知、下单和撤单次数均为零。混合名单 `[B, 另一族设备, A]` 只向 B、A 依次交付本族参数，完成回调逆序到达时仍按 B、A 返回单据。参数多一份或少一份均在首次下单前交回空结果。设备生命周期专项还通过真实族入口验证了第二台拒收时对第一台的撤单。

DeviceCore 6/6、FamilyCore 17/17、三个任务库各 1/1、设备生命周期专项 8/8、仿真版 11/11、主程序 8/8 通过。FamilyCore 两项保存测试首次无法使用默认临时目录，改用独立临时目录后整套通过。主程序干净整编、单头编译及 8 秒离屏冒烟通过，冒烟标准错误与既有 215 字节基线逐字节一致。`LiDAR_DataACQ_qmllint` 首次并行生成 Qt 元类型时出现 MSB8066，串行重跑通过。

## 2026-11-27 批量请求与完成单据分型（用户定）

DeviceCore 的编译期断言验证批量构造接受 `Params`，拒绝左值和右值 `Orders`。运行时保留第一轮两台设备的结果，用同一份参数启动第二轮，先让 A 完成并处理事件，确认协程仍挂起，再让 B 完成，按身份核对两份结果都来自第二轮。独立 Release 构建和 6 项 CTest 通过，包含构造分配失败与批量参数接管的复制次数检查。

Windows/MSVC 使用本地配套源码。FamilyCore 17/17、设备生命周期专项 8/8、主程序 8/8、仿真版 11/11 通过。FamilyCore 的增量配置用例从干净的测试副本启动。主程序 Release 整编、单头编译及 qmllint 通过，离屏启动 8 秒的标准错误与原有 215 字节基线一致。

## 2026-11-27 设备取消回调每次安装只消费一次（用户定）

DeviceCore 在 Windows/MSVC Release 下逐个编译公开头，6 项 CTest 全部通过。测试从设备释锁入口触发持有长字符串的回调，确认回调执行一次且释锁期间分配次数为零。递归响铃和回调内换装的用例还检查了旧回调捕获的资源在换装期间仍存活、返回后释放。

设备生命周期专项 8/8 通过，覆盖两台设备先后释放同一枚令牌，取消回调总共执行一次。主程序 Release 干净整编零警告，单头编译和主程序 qmllint 通过。显式构建 `laser_assembly` 后主程序 CTest 8/8 通过。整编后的程序离屏运行 8 秒，标准错误与原有的 215 字节字体提示基线一致。

## 2026-11-27 任务进度按值通知（用户定）

Windows/MSVC Release 使用本地配套源码。FamilyCore 独立构建（含公开头）和 CTest 17/17 通过；FixedTask、CycleTask、SnakeTask 各自独立构建和页面测试 1/1 通过。生命周期专项 8/8、主程序 CTest 8/8、simonly CTest 11/11 通过。

三种任务均验证定位与采集的阶段、束号和交付数。停止后在同一主线程调用中重新启动，再定向分派旧任务排队的刷新，逐条核对发出的新进度。仿真应用实际创建三种任务的有窗口及无窗口页面，核对它们消费的信号参数。两套应用的 `all_qmllint` 均通过；分别有 46、30 条告警，均位于本次改动以外的 QML 文件。主程序离屏启动 8 秒，标准错误与上轮冒烟基线逐字节一致。

## 2026-11-26 整组试锁后显式启动协程（用户定）

Windows/MSVC Release 使用本地源码。DeviceCore 6/6、FamilyCore 17/17、定点／环形／蛇形任务页各 1/1、主程序 8/8、设备生命周期专项 8/8、仿真版 11/11 通过。部分试锁失败用例只向第一台空闲设备下单，第二台由他人占用，验证业务体零执行、两台零下单及原占用者保留。单卡与任务启动入口均检查了拒绝日志。重复启动、排队完成和析构取消沿各自路径验证。

主程序单头编译、qmllint 和 8 秒离屏冒烟通过，默认字体环境下标准错误与既有 215 字节基线相同。FamilyCore 使用构建目录作为临时目录，增量一致性测试从干净的生成副本开始。主程序 CTest 使用 Qt、libserialport 和 Npcap 运行库路径。

## 2026-11-26 历史记录统一按继承关系准入（用户定）

Windows/MSVC Release 使用本地源码联调。Algorithm 4/4、ChartCore 4/4、FamilyCore 17/17、SimCardDevice 4/4、主程序 8/8、风廓线专项 1/1，共 38/38 通过。编译期验证具体墙钟元素和公开子类可入环，私有子类、只有时间字段的记录、单独时间点和裸共享份额均被拒绝。运行验证覆盖重复与倒退时刻、区间端点、风羽原帧的保活与覆盖释放，以及场景采样。主程序 qmllint 和 8 秒离屏冒烟通过，标准错误与既有字体提示基线逐字节相同。

## 2026-11-26 风廓线帧共用墙钟基类（用户定）

Windows/MSVC Release 使用本地依赖源码。Algorithm 4/4、ChartCore 4/4、FamilyCore 17/17、SimCardDevice 4/4、cdl5Device 4/4、主程序 8/8，以及风廓线和后端边界专项各 1/1，共 43/43 通过。覆盖四束反演、缺测和静风、非均匀高度插值、排队绘图的帧身份与历史覆盖后的释放。保存用例让测量与同步时刻相差 10 秒，核对文件名、JSON 时间和风层数值。主程序 qmllint 通过，8 秒离屏冒烟的标准错误与既有 215 字节字体提示基线逐字节一致。

独立后端边界探针显式提供了 ChartCore 的数据头目录，使用单位缩放验证 100 m 起点。CDL5 离线流水线在默认临时目录创建失败后，将 TEMP/TMP 指向构建目录并重跑通过。

## 2026-11-26 集中生成完整会话目录名（用户定）

FamilyCore `908140a` 的 `AcqSaver::sessionDir(deviceName, sessionTime)` 返回完整目录名。任务与四个型号的单卡测试直接使用返回值。Windows Release 测试共 43/43 通过，覆盖跨午夜、同毫秒双卡独立落盘和任务序列。CDL5 四槽模拟帧的两份回放 JSON 均与旧输出逐字节相同。主程序 qmllint、8 秒离屏冒烟和九图页装配通过。

## 2026-11-26 单层设备会话目录与帧文件前缀（用户定）

FamilyCore `a74beaf` 将文件命名入口收为 `sessionDir(RxTime)` 与 `fileName(prefix, RxTime)`。库内保存专项实际写入跨午夜的两类文件，核对同毫秒的两张卡各自拥有 `wind_` 和 `profile_` 文件。任务序列专项逐卡核对设备标识在前、各束沿用原会话及同步结束后换会话。固定会话上下文的 CDL5 四槽模拟帧回放中，两种新文件名对应的 JSON 字节均与旧版一致。

Windows Release 下 FamilyCore 17/17、CDL5 4/4、HFNL 1/1、LidarQ 1/1、SimCard 4/4、主程序 8/8、设备生命周期与任务序列专项 8/8 通过。主程序使用本地依赖构建，qmllint、8 秒离屏冒烟与九个图页装配均通过。

## 2026-11-26 保存入口显式接收通道类型（用户定）

FamilyCore `cddae5b` 的签名直接区分采集与风廓线通道。编译期验证同规格数组、不同规格的参数组合、带不可复制附加字段的型号通道，以及两类通道混传时的拒绝。Windows Release 验证通过：FamilyCore 17/17、CDL5 4/4、HFNL 1/1、LidarQ 1/1、SimCard 4/4、主程序 8/8。主程序以本地依赖完成 qmllint、8 秒离屏冒烟和九个图页装配。复用同一份 CDL5 四槽模拟帧，采集 JSON（2,845,244 字节）与风廓线 JSON（43,549 字节）分别与上版逐字节一致。

## 2026-11-25 从通道数据创建保存任务（用户定）

FamilyCore `919f05f` 的保存专项覆盖同规格数组、混合规格元组、关闭保存，以及调用方释放通道后写出风廓线。编译检查核对了三种谱轴的八种映射组合和两种高度轴，也验证了带不可复制附加字段的型号通道可以直接交给保存入口。

Windows Release 下 FamilyCore 17/17、CDL5 4/4、HFNL 1/1、LidarQ 1/1、SimCard 4/4、主程序 8/8 通过。主程序使用本地依赖构建，qmllint、8 秒离屏冒烟和九个图页装配均通过。以同一份 CDL5 四槽模拟帧回放，采集 JSON（2,845,244 字节）和风廓线 JSON（43,549 字节）都与改动前逐字节一致。

## 2026-11-25 保存直接写通道 JSON 子对象（用户定）

FamilyCore `aacd300` 删除通道级写入回调。两种通道数组持有按轴映射构造的只读子对象，风廓线字段持有原始帧。保存专项验证均匀和逐点高度下，调用方释放帧后仍可写出高度与测量值。FamilyCore 17/17、CDL5 4/4、主程序 8/8 通过，qmllint 和 8 秒离屏冒烟通过。复用同一份 CDL5 四槽模拟帧，采集和风廓线 JSON 均与改动前逐字节一致。

## 2026-11-25 通道对象按轴映射推导成员数（用户定）

FamilyCore `b70fa49` 按实际生成的字段构造 `JsonObject<N>`。MSVC 编译验证覆盖距离、频率、风速三轴的八种组合（7～10 项）和两种高度轴（5 或 6 项）。将全均匀通道误写成 9 项时，编译在该类型检查处失败。Windows Release 下 FamilyCore 17/17、CDL5 4/4 通过。同一四槽模拟帧的采集 JSON（2,845,244 字节）和风廓线 JSON（43,549 字节）均与改动前逐字节相同。主程序 Windows Release 构建、CTest 8/8、qmllint 和 8 秒离屏冒烟通过。

## 2026-11-25 保存入口直接接收通道数组（用户定）

FamilyCore `9cee2cf` 的 `saveWind` 和 `saveProfile` 显式接收通道数组、帧时间、设备名和采集参数。Windows Release 的 17/17 项测试通过，覆盖释放 Collector 后再保存、不同网格混排以及 UTF-8 设备名写入风廓线。四个官邸的独立测试通过，CDL5 4/4、HFNL 1/1、LidarQ 1/1、SimCard 4/4。

同一份 CDL5 四槽模拟帧经 UDP 回放，采集 JSON 与旧版逐字节相同（2,845,244 字节）。风廓线 JSON 仅增加 `,"card":"Cdl510K"`，由 43,532 增至 43,549 字节，去掉这 17 字节后与旧版逐字节相同。主程序 Windows Release 构建、CTest 8/8、qmllint、8 秒离屏冒烟及九个采集图页的装配检查均通过。独立设备生命周期专项通过 8/8。

## 2026-11-25 采集与风廓线通道共用保存规范（用户定）

FamilyCore `64842e9` 在 Windows Release 通过 17/17 项测试。保存专项用两种距离轴核对 JSON，并验证前一路风廓线为空时，后一路仍写出自身携带的名称。四个采集卡官邸的独立测试通过，CDL5 4/4、HFNL 1/1、LidarQ 1/1、SimCard 4/4。同一份 CDL5 四槽模拟帧回放生成的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与修改前逐字节一致。

主程序 Windows Release 构建、CTest 8/8、qmllint 和 8 秒离屏冒烟通过。装配测试按离线状态和 480 m 镜面绘图零点取样，验证九个图页及每张风廓线图对本通道帧的共享引用。

## 2026-11-25 JSON 节点和保存入口用返回值传递失败（用户定）

FamilyCore `739c053` 通过 Windows Release 构建和 CTest 17/17。Windows 和 Linux x86_64 验证了打开目录或缺失父目录时返回 `false`，嵌套数组节点返回 `false` 后只留下已写前缀，同一文档可重试并保存完整内容。Linux 使用 `/dev/full` 核对了实际输出失败的返回值。CDL5 四槽模拟帧生成的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与基线逐字节一致。

主程序 Windows Release 增量构建、CTest 8/8 和 qmllint 通过，8 秒离屏启动的标准错误与上一轮基线逐字节一致。

## 2026-11-25 Writer 只在本次文档保存期间存在（用户定）

FamilyCore `c129061` 通过 Windows Release 构建和 CTest 17/17。Windows 与 Linux x86_64 使用同一份常量文档验证写入中断后原异常和已写前缀可见，随后原路径重试及改路径保存均成功。CDL5 四槽模拟帧的采集 JSON 和风廓线 JSON 与基线逐字节一致。

主程序 Windows Release 增量构建、CTest 8/8 和 qmllint 通过。原启动入口离屏运行 8 秒，标准错误与上一轮基线逐字节一致。

## 2026-11-25 JSON 对象按值持有成员（用户定）

FamilyCore `e596ecc` 通过 Windows Release 构建和 CTest 17/17。保存测试覆盖成员值的所有权转移、空指针省略字段、显式 `JsonNull` 写出字段以及数组空项保留索引。Linux x86_64 通过文档写入中断和重试测试。CDL5 四槽模拟帧的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与基线逐字节一致。

主程序使用本地 FamilyCore 完成 Windows Release 增量构建，CTest 8/8 和 qmllint 通过。原入口离屏运行 8 秒，标准错误与上一版基线逐字节一致。

## 2026-11-25 JsonDocument 在 save 内管理文件流（用户定）

FamilyCore `f1cf21d` 的 Windows Release 构建和 CTest 17/17 通过。Windows 与 Linux x86_64 的文件测试验证了写出中断后保留原始错误和已写前缀，正常保存和异常返回后都可立即改名，同一文档可重试或改用另一条路径。CDL5 四槽模拟帧生成的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与基线逐字节一致。

主程序使用本地 FamilyCore 完成 Windows Release 增量构建，通过 CTest 8/8 和 qmllint。原入口离屏运行 8 秒，标准错误与上一版逐字节一致。

## 2026-11-25 保存时传入目标路径和输出文件流（用户定）

FamilyCore `d350804` 通过 Windows Release 构建、公开头编译和 CTest 17/17。Windows 和 Linux x86_64 用同一测试验证写出中断后文件流已关闭，可用原流重试。原流销毁后，同一文档可改用另一条流和路径保存；误传已打开的流会被拒绝，原流仍可用。CDL5 四槽模拟帧的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与原基线逐字节一致。

主程序使用本地 FamilyCore 完成 Windows Release 增量构建，通过 CTest 8/8 和 qmllint。原入口离屏运行 8 秒，标准错误与上一版基线逐字节一致。

## 2026-11-25 采集与风廓线 JSON 直接写入最终文件（用户定）

FamilyCore `c17ac21` 通过 Windows Release 构建、公开头编译和 CTest 17/17。Windows 与 Linux x86_64 运行同一文件测试，确认覆盖写入中途抛错后，最终文件精确保留已写的 JSON 前缀，再次保存得到完整内容。CDL5 四槽模拟帧回放生成的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）均与原基线逐字节一致。

主程序使用本地 FamilyCore 完成 Windows Release 增量构建、CTest 8/8、qmllint 及 8 秒离屏冒烟。启动标准错误与上一版基线逐字节一致。

## 2026-11-25 JsonDocument 交出独占文件句柄，AcqSaver 持锁发布（用户定）

FamilyCore `ce046bc` 通过 Windows Release 构建、公开头编译和 CTest 17/17。Windows 和 Linux x86_64 均执行了同一份文件句柄专项，验证文档销毁后仍可持锁读回、拒绝第二次独占打开、跨目录改名替换、改名失败后的重试，以及写出异常后再次保存。Windows 的采集保存专项还验证了目标文件被占用时保留旧内容、清理暂存，并在释放目标后成功发布。

CDL5 四槽模拟帧回放的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与基线逐字节一致。主程序通过 Windows Release 增量构建、qmllint、CTest 8/8 和原入口 8 秒离屏冒烟，标准错误与上一版逐字节一致。

## 2026-11-25 JsonDocument 持有写入器和目标路径（用户定）

FamilyCore `10474d5` 通过 Windows Release 构建、公开头编译与 CTest 16/16。保存专项验证在中文路径发布文件、节点写到半途失败后原文件仍完整、暂存目录被清理，以及同一文档能重新写出完整根对象。CDL5 用同一份四槽模拟帧回放，采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与上一版逐字节一致。

主程序使用本地 FamilyCore 源码增量构建 Windows Release，通过 qmllint 和 CTest 8/8。原入口离屏运行 8 秒，标准错误与上一版基线逐字节一致。

## 2026-11-25 采集 JSON 由根对象直接写出（用户定）

FamilyCore `0ee08f4` 的 Windows Release 构建、公开头编译和 CTest 16/16 通过。保存专项直接写出对象、整数和异构数组根节点。CDL5 使用同一份四槽模拟输入回放四束，采集 JSON（2,845,244 字节）及风廓线 JSON（43,532 字节）均与基线逐字节一致。

主程序本地 Windows Release 增量构建和 CTest 8/8 通过，原启动入口离屏运行 8 秒，标准错误与上一版基线逐字节一致。

## 2026-11-25 JSON 对象共享成员，成员独占字段值（用户定）

FamilyCore `4e4657c` 的 Windows Release 构建、公开头编译及 CTest 16/16 通过。保存专项验证值节点移动前后地址一致、两个对象共享成员直至最后释放，以及省略空成员和写出带键的 `null`。用同一份四槽模拟输入回放 CDL5，采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）分别与基线逐字节一致。

主程序通过本地源码覆盖构建 Windows Release，qmllint 和 CTest 8/8 通过。原入口离屏运行 8 秒，标准错误与上一版逐字节一致。

## 2026-11-25 JsonNumber 共享持有原帧的定长数组（用户定）

ChartCore `4edc19c`、FamilyCore `4bc6db1` 在 Windows Release 独立构建并通过公开头编译，CTest 分别为 4/4、16/16。ChartCore 验证了数组地址、共享控制块、原帧保活与释放及空份额。FamilyCore 保存专项覆盖径向风缺测值、缺失结果的空数组和 Collector 释放后的写出。使用相同四槽模拟输入回放 CDL5，采集 JSON（2,845,244 字节）与风廓线 JSON（43,532 字节）分别与基线逐字节一致。

主程序通过本地源码覆盖构建 Windows Release，qmllint 和 CTest 8/8 通过。原入口离屏启动 8 秒，标准错误与上一版逐字节一致。

## 2026-11-25 定长 JSON 数组共享持有异构元素（用户定）

FamilyCore `391fd1d` 的 Windows Release 构建、公开头编译和 CTest 16/16 通过。保存专项覆盖混合节点的顺序、共享元素的修改与释放、空指针、显式空值和零长度数组。CDL5 回放同一份四槽模拟输入，采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与基线逐字节一致。

主程序 Windows Release 增量构建、qmllint 和 CTest 8/8 通过。原启动入口离屏运行 8 秒，标准错误与上一版逐字节一致。

## 2026-11-24 JSON 对象成员按值持有具体节点（用户定）

FamilyCore `1d30020` 的 Windows Release 构建、公开头编译和 CTest 16/16 通过。保存专项验证源字符串改写并离开作用域后，成员仍写出构造时的原值，并通过含独占资源的数组节点验证右值移动。CDL5 回放同一份四槽模拟输入，采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）与修改前逐字节一致。

主程序 Windows Release 增量构建、qmllint 和 CTest 8/8 通过。原启动入口离屏运行 8 秒，标准错误与上一版基线逐字节一致。

## 2026-11-24 JSON 值与对象成员的定义顺序（用户定）

FamilyCore `e2a4b42` 将 `JsonValue` 的七个通用子类集中定义，随后定义独立的 `JsonMember`。Windows Release 构建、公开头编译和 CTest 16/16 通过。保存专项覆盖对象成员的键转义、嵌套值写入，并在编译期验证成员不能作为文档根值。

主程序 Release 增量构建通过，离屏运行 8 秒，标准错误与上一版基线逐字节一致。

## 2026-11-24 JSON 值的继承约束（用户定）

FamilyCore `5c65f06` 的独立 Windows Release 构建、公开头编译和 CTest 16/16 通过。保存专项用一个仅有同名 `write` 的无关类型验证文档根、对象成员、数组元素三个入口都在编译期拒绝，并通过同一组基类指针写出字符串和空值。CDL5 使用上一轮的四槽模拟输入回放四束，生成的采集 JSON（2,845,244 字节）和风廓线 JSON（43,532 字节）分别与修改前逐字节一致。

主程序 Windows Release 构建、qmllint 和 CTest 8/8 通过。离屏运行 8 秒，标准错误与上一版基线逐字节一致。

## 2026-11-24 采集 JSON 递归写入（用户定）

FamilyCore `3e7f4d2` 将采集帧与风廓线接入同一个 JSON 文档写入入口。Windows Release 独立构建、公开头逐个编译和 CTest 16/16 通过。保存专项另对标量根、大整数、带内嵌空字符的键、空容器和嵌套数组进行验证，确认数组在写入时读取源数据。

使用同一份四槽 CDL5 模拟输入，分别用重构前后的 Windows 程序回放四束，核对三个输出通道。采集 JSON 的 2,845,244 字节和风廓线 JSON 的 43,532 字节分别与原程序输出完全一致。

另用含六位有效数字舍入中点的输入复核，两版的两份文件也逐字节一致。CDL5 探针在两版均报告谱值比对失败，其期望值使用 Qt 舍入，保存器按既定格式采用标准库舍入。

主程序 Windows Release 增量构建、qmllint、CTest 8/8 通过。原启动程序离屏运行 8 秒，标准错误与上一轮基线逐字节一致。

## 2026-11-24 采集 JSON 测量数组定宽对齐（用户定）

FamilyCore `db4fa18` 的保存专项按原始字节检查六位整数尾数、带符号三位指数，以及零和 `null` 的前导空格。谱值样本包含负数、舍入中点、进位、最小正次正规数、最大有限值、无穷和 NaN，并用 Qt JSON 解析器核对读回值。风廓线按水平风向、水平风速和垂直风速逐项核对右对齐的零与缺测。

Windows Release 构建及公开头编译通过，FamilyCore CTest 16/16。CDL5 模拟收包至落盘专项通过，覆盖均匀和混合距离轴。主程序增量构建、qmllint、CTest 8/8 通过，离屏运行 8 秒的标准错误与上一轮基线逐字节一致。

## 2026-11-24：采集 JSON 改用 RapidJSON（用户定）

FamilyCore `cb0bb7a` 使用 RapidJSON 1.1.0 逐段输出。Windows Release 公开头编译通过，FamilyCore CTest 16/16，保存和处理专项各连续通过三次。保存专项用独立解析器读回含控制字符的 UTF-8 文本、六位舍入的谱值，以及六位精度不足以还原的非均匀距离和高度。CDL5 模拟收包流水线通过，逐项核对均匀和混合距离轴、功率谱及风廓线。

主程序 Release 增量构建、qmllint 和 CTest 8/8 通过，离屏启动 8 秒的标准错误与上一轮基线逐字节一致。本地试打包的 `licenses/RapidJSON.txt` 与固定源包许可的 SHA256 相同，交付目录使用干净 PATH 启动 8 秒通过。运行专项时将 TEMP/TMP 指向可写构建目录，主程序测试沿用启动入口的运行库 PATH。FamilyCore 入口一致性测试首次遇到上轮在测试副本中生成的标记，清理该标记后重跑全库通过。

## 2026-11-24：采集保存错误输出到标准错误（用户定）

FamilyCore `03f577a` 删除 AcqSaver 对 QDebug 的依赖。保存专项分别以普通文件阻挡建目录、以目录占据目标文件名，直接捕获标准错误，按整行核对操作、中文路径、系统错误原因和换行。Windows Release 公开头编译通过，保存专项连续三次通过。主程序 Release 增量构建通过，离屏运行 8 秒的标准错误与基线逐字节一致。

## 2026-11-24：采集保存与任务会话使用标准库墙钟（用户定）

FamilyCore `bc32d8c` 的保存专项以本地午夜为界。会话在前一天 23:59:59.999 开始，次日 00:00:00.007999 采到的帧保存在原会话目录，文件名时间为 000000_007，JSON 时间为 00:00:00.007。另核对了整秒输出的三位零。

Windows Release 主程序与 FamilyCore 公开头编译通过。设备生命周期、三种任务采集序列、DAQ 请求生命周期均通过，覆盖未启动的空时间、界面开始时间及会话在指定束末尾切换。主程序 CTest 8/8 通过，离屏运行 8 秒，标准错误与基线逐字节一致。

## 2026-11-24：AcqSaver 改用标准库写盘（用户定）

FamilyCore `799ccd1` 将路径拼接、暂存、写入和发布迁到标准库，四个采集型号在设备边界转换 UTF-8 标识。Windows 上，保存与处理专项各连续通过三次，覆盖同名文件替换、首次可读即为完整 JSON、中文路径、控制字符和失败日志。公开头编译、CDL5 模拟收包至落盘流水线、DAQ 请求生命周期和主程序 Release 构建通过。主程序 CTest 8/8，离屏运行 8 秒的 stderr 与相同字体设置下的基线逐字节一致。

浮点对比包含 6 位和 17 位精度、随机 double 位模式、零和非有限值。40,022 次对比中，12 次输出与 Qt 有末位舍入差异。按用户裁定采用标准库原生舍入，保存用例核对 123456.5 在 6 位有效数字下写为 123456。

## 2026-11-24：AcqSaver 移除 QByteArray 依赖（用户定）

FamilyCore `60099f8` 改用标准字符串构造 JSON 转义缓冲。保存专项通过中文、引号、反斜杠、全部控制字符及落盘字节检查。对普通数值、舍入边界、非有限值和随机 double 位模式，分别按 6 位和 17 位有效数字比对新旧输出，40,022 次逐字节一致。Windows Release 构建通过，FamilyCore 15 项 CTest 和干净目录中的增量依赖入口用例通过；主程序 CTest 8/8，离屏运行 8 秒，stderr 与基线一致。

## 2026-11-24：采集卡官邸自行发布通道结果（用户定）

FamilyCore `e635e74` 移除族设备的通道别名和结果信号。CDL5 `585561a`、HFNL `43d8236`、国耀 `55b2187` 和仿真卡 `df1c788` 继续向各自的 QML 页面发送原有的只读通道元组；保存入口在编译期检查通道读口。生命周期探针用只有原始字节的 Collector 实例化族设备，验证完成帧交付与取消。

Windows Release 下，FamilyCore 的 15 项 CTest 及独立干净目录中的增量入口用例通过，四个官邸的独立测试共 10/10 通过。设备生命周期 8/8；主程序在配置 Qt、Npcap、libserialport 运行库路径后 CTest 8/8，原启动入口对应的程序离屏运行满 8 秒，stderr 与基线一致。

## 2026-11-24：云台实测位形统一换算世界角（用户定）

FamilyCore `1c8ab9e` 和 McztDevice `c6c9cd3` 已移除型号专用回显入口。核查各仓生产调用，云台实时回调与任务采集上下文均通过 `worldOf` 换算。天顶附近及越顶后的角度连续性见[待办](backlog.md)。

两库 Release 构建通过。铭辰离屏专项 1/1 通过，覆盖天顶带内代表角、带外姿态及非零安装标定。FamilyCore 首轮 CTest 14/16 通过，另两项分别受旧增量测试副本与临时目录不可用影响，改用独立临时目录后原用例分别通过。主程序采用相邻源码增量构建，离屏运行满 8 秒，启用 Qt 标准错误输出后与既有基线逐字节一致。

## 2026-11-23：DeviceBase HandleView 日志视图（用户定）

- `DeviceBase` 新增嵌套 `HandleView` 接口和纯虚 `handle()`；两个 `Device` 特化各持一个同对象视图，`logMessage()` 直接转发到继承的 Handle 信号。
- `GMBFamily::setMounting()` 的失败日志改为 `device().handle().logMessage()`，删除族层 `logMountingFailure()` 纯虚口和 `GMBDevice` 的同名覆写。
- 验证：DeviceCore CTest 6/6；FamilyCore CTest 16/16；SimCardDevice CTest 4/4；主程序 CTest 8/8；设备生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：族基虚 device 与静态实现（用户定）

- `FamilyBase` 重新提供纯虚 `device()`，返回 `DeviceBase&`；`FamilyDevice` 以 `final` 覆写该接口并直接返回 `*this`，不做运行期交叉转换。
- `DeviceCoro` 的设备名单恢复为 `DeviceBase` 引用，锁的获取与释放继续走 `tryLock()` / `releaseLock()`。
- `TaskBase`、`FixedTask`、`CycleTask`、`SnakeTask`、`SimCardDevice` 和 `GMBFamily::setMounting()` 恢复经 `device()` 访问 `DeviceBase` 机制面。
- 验证：DeviceCore CTest 6/6；FamilyCore CTest 16/16；SimCardDevice CTest 4/4；主程序 CTest 8/8；设备生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：仿真卡连接身份与 QML 云台注册（用户定）

- `SimCardParams::sourceKey` 改为 `const void*` 对象地址，仅用于比较连接身份，不再依赖 `objectName`。
- `SimCardDevice` 删除 `objectOf` 与 C++ `destroyed` 注销链，新增 `removeGimbal`；两个 QML 页面按连接阶段在 `Acquired` 注册、`AboutToRelease/Released` 注销云台。
- 验证：SimCardDevice CTest 4/4；主程序 CTest 8/8；设备生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：GMB 族基安装标定与 FamilyBase 交叉转换（用户定）

- `FamilyBase::device()` 改为非虚交叉转换，直接在同一对象上取 `DeviceBase&`；`FamilyDevice` 不再覆写该接口，测试端点同步删除旧覆写。
- `GMBFamily` 直接持有 `WorldModel mounting_`，`mounting()` 按值返回，`setMounting()` 在族基完成验锁、写入和通知；`GMBDevice` 不再保存标定或覆写这两个接口，失败日志经 `logMountingFailure()` 转发到具体 Handle 的 `logMessage`。
- 设备生命周期探针的 QML 夹具改为 `property var gimbalWatcher: Connections`，修复 `QtObject` 内直接声明 `Connections` 的语法错误，生命周期专项恢复通过。
- 验证：DeviceCore CTest 6/6；FamilyCore 独立构建与 CTest 16/16；主程序 CTest 8/8；设备生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：held 与 holder 按值返回（用户定）

- `DeviceCoro::promise_type::held()` 改为按值返回 `std::shared_ptr<const DeviceLock>`，不再借用 promise 内部的 `shared_ptr`；`locked()` 和析构 `ring()` 行为保持。
- `DeviceLock::holder()` 改为按值返回 `std::string`，删除 `const &` / `const &&` 重载，类型断言同步更新。
- 验证：DeviceCore 6/6、FamilyCore 16/16；主程序 CTest 8/8、生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：measured 按值返回（用户定）

- `GMBCollector::measured()` 改为返回 `std::optional<PanTiltModel>` 值快照，删除 `const &` / `const &&` 重载，不再借用收集器内部观测槽。
- `TaskBase` 和 Collector 测试同步改为值语义，验证左值和右值读取以及完成后的观测值保持。
- 验证：FamilyCore 16/16；主程序 Release 整编与 CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-23：逐轴误差收回模型基类（用户定）

- `GimbalModel::distance` 改为 `axisDistances`，返回逐轴 `std::array<double, N>`，基类只计算误差，不合并或判定容差。
- `GMBCollector` 直接消费逐轴误差，分别使用 `panTolerance_`、`tiltTolerance_`；测试与探针按各自需要取 `std::ranges::max`，不再以测试兼容性保留旧生产接口。
- 验证：DeviceCore 6/6、FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 CTest 8/8、生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：DeviceCore 与 FamilyCore 生产头文件审查（用户定）

- 逐文件读完 DeviceCore 的 `DeviceBase.h`、`DeviceCoro.h`、`FamilyBase.h`、`RunBase.h`，以及 FamilyCore 的 DAQ/GMB 全部生产头和 `TaskBase.h`。
- 除已修复的连续重复 `if (!lock)` 外，未再发现新的生产控制流或对象寿命错误；清理了旧 `FamilyCore` 路径、`assemble`、`value<I>()` 等失效注释及无效标准库包含。
- 对当前 12 处 `if (!lock)` 逐处核对上下文，无连续重复；旧接口名 `LockRequest`、`HeldLock`、`releaseAll`、`AwaitableDevice`、`TypedDAQCollector` 在生产头中无残留。
- 验证：DeviceCore 6/6、FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 CTest 8/8、生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：FamilyBase 归入 DeviceCore（用户定）

- `FamilyBase.h` 从 FamilyCore 移到 DeviceCore，与 `DeviceCoro`、`RunAwaiter` 同属机制层；`FamilyLike` 和 `FamilyDevice` 一并迁移。
- 删除 `AwaitableDevice` 结构约束，`RunAwaiter` 直接要求 `FamilyLike`；DeviceCore 测试端点改为真正继承 `FamilyBase`。
- 验证：DeviceCore 6/6、FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 CTest 8/8、设备生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：锁令牌直传并删除 HeldLock（用户定）

- 删除 `LockRequest` 和 `HeldLock`。调用方创建 `DeviceLock`，协程直接接收令牌与设备名单；`promise_type` 构造函数仍负责加锁和失败回滚，`final_suspend` 与析构负责最终释放。
- 协程令牌按值传递，避免异步恢复时引用悬空；`final_suspend` 释放设备锁，令牌可随已完成协程帧保留到帧销毁。
- 验证：DeviceCore 6/6、FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 Release 整编与 CTest 8/8、设备生命周期 8/8；simonly CTest 11/11。

## 2026-11-23：startTest 使用标准路径（用户定）

- `DAQDevice::startTest` 的保存目录参数改为 `std::filesystem::path`，族层不再包含 `QUrl` 或 `QDir`。
- 官邸的 Qt 槽继续接收 `QUrl`，只在 QML 边界用 `QDir::filesystemPath()` 转换；空路径仍拒绝启动，保存目录和会话快照保持。
- 验证：FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 Release 整编与 CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-23：风廓线消费归官邸（用户定）

- `DAQDevice` 删除 `profileTypes`、`onConsume` 和族级四束历史，只保留单卡测试、收包入口与 `channelsReady`。
- 四个官邸显式定义 `Profiles`，直接完成通道通知、保存、四束历史和风廓线反演；LidarQ 保留几何模板内的 `profilesReady` 虚接口。
- 验证：FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 Release 整编与 CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-22：DAQ 帧与算法合并入口（用户定）

- `DAQFrames.h` 统一承载 `WindProfileFrame`、`RadialWindCalculation` 和 `WindProfile`，删除 `RadialWind.h` 与 `WindProfile.h`；各官邸、任务和测试统一 include，行为不变。
- 验证：FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 Release 整编与 CTest 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-22：DAQ 通道结果归官邸（用户定）

- 删除 `DAQChannel`、`DAQChannelLike` 和 `TypedDAQCollector`。四个官邸直接继承 `DAQCollector`，自有结果类型、Frame 元组与收集状态；径向风/CNR 由官邸调用共享算法生成。
- `DAQDevice` 通过通道 `RangeType` 静态展开风廓线，保存层从帧内 `Grid2D` 推导轴；没有恢复类型擦除或动态通道检查。
- 迁移后评审未重新抽基：剩余重复仅为少量帧状态和字段形状，没有恢复统一通道包装的必要。
- 验证：FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 Release 整编、CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-22：风场读取迁入仿真官邸（用户定）

- `windAt` 与 `hasValidGrid` 从 FamilyCore 的 `WindProfile` 迁入 `LidarForward`，族层只保留多波束反演；仿真读取仍支持递增、递减和负缩放。
- SimSpectrumGenerator、正向模型与相关测试改用新入口；cdl5 混合门测试使用局部插值辅助，不依赖仿真官邸。
- 验证：FamilyCore 16/16、cdl5 4/4、SimCard 4/4；风廓线专项 1/1；主程序 Release 整编、CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-22：单调 Mapping 支持逆映射（用户定）

- `LinearMapping`/`NonLinearMapping` 新增 `indexAt`，`MonotonicMappingLike` 单独约束；非单调 `TableMapping` 不提供反查。
- 线性映射小步长返回 0，其余按公式反算并钳到 `[0,N]`；非均匀映射域外按首尾距离取端点，域内二分并返回分数下标。
- `windAt` 统一经 `Range::indexAt(heightM / scale)` 定位，支持递减轴和负缩放，不再自带方向相关查找逻辑。
- 验证：ChartCore 4/4、FamilyCore 16/16、SimCard 4/4；风廓线专项 1/1，覆盖递减与负缩放；主程序 Release 整编、CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-22：分数下标插值归 Mapping（用户定）

- 三种 Mapping 统一提供 `interpolate(double)`，`MappingLike` 同步约束；越界取端点，非有限输入返回 NaN。
- 径向风计算直接使用 `Wind::interpolate`，删除 `windAtBin`；CDL5 五个验收频率点改由 `Cdl5Wind::interpolate` 直接验证，换算结果不变。
- 验证：ChartCore 4/4、FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 Release 整编、CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-22：DAQ 谱类型携带风速映射（用户定）

- `Grid2D` 增加可省略的第三映射类型，DAQ 使用 `Grid2D<Range, Frequency, Wind>` 绑定频率轴和风速换算；`SurfaceItem` 同步接收三种类型实参。
- `RadialWindCalculation::Calc` 只接收谱并推导 `Wind`，`DAQChannel` 删除 `windMapping` 对象及对应重载；四个采集官邸与测试全部迁移，计算和落盘行为不变。
- 验证：ChartCore 4/4、FamilyCore 16/16、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序 Release 整编、CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11。

## 2026-11-22：GMB 参数集合在启动预检构造（用户定）

- `TaskBase::start` 逐束调用官邸 `paramsFor`，完整 `GMBParameters` 集合构造成功后才创建协程；Fixed/Cycle/Snake 的 `run` 只接收该集合，不再接受原始目标或重复校验。
- QML 预览同样调用 `paramsFor`，同时检查当前停稳与两轴速度；`GMBFamily::withinTravel` 及官邸实现删除。simonly 预览和启动共用 30/20°/s 草稿。
- DAQ 参数的官邸归属、异构累积时长和跨官邸误递问题已记入[待办](backlog.md)，本轮未改 DAQ 请求链。
- 验证：FamilyCore 16/16；主程序 Release 整编、CTest 8/8、设备生命周期 8/8；simonly Release 构建与 CTest 11/11；主程序及 simonly `all_qmllint` 均返回 0。

## 2026-11-22：世界指向历史移出模型层（用户定）

- `WorldPoseHistory` 与 `WorldPoseHistoryPtr` 从 `GimbalModel.h` 原样迁入 ChartCore 的 `ChartTypes.h`，QML 登记、角度图生产和仿真采样行为不变。
- 验证：ChartCore 4/4、FamilyCore 16/16、SimCard 4/4；主程序 Release 整编通过、CTest 8/8、设备生命周期 8/8。
- 两个旧独立 boundaries 构建目录仍缺现行 ChartCore `DataArrays.h` 依赖配置，未作为本轮验证依据；主程序整编和现行生命周期构建通过。

## 2026-11-21：去噪成为必经步，保存原谱（用户定）

- 解码后先扣各槽第一个距离门的本底，再用去噪谱拟合径向风/CNR 并绘图；采集 JSON 的 `spectrum` 是未去噪原谱，轴与门数全量。
- 镜面遮蔽改为绘图配置 `rangeMask`（CDL5 6/15/30 m 各 80/32/16），第 mask 门当 0 m、距离与高度归零；帧类型与 Collector 不再带遮蔽。
- 验证：ChartCore 4/4、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4、FamilyCore 16/16；主程序整编零警告、CTest 8/8、设备生命周期 8/8、8 秒离屏冒烟与基线一致。

## 2026-11-21：绘图遮蔽镜面之前的距离门（用户定）

- CDL5 镜面在 480 m；功率谱、径向风/CNR、风廓线绘图都从镜面之后开始，第 i 个门当图上的第 0 门。6/15/30/60 m 门宽对应遮蔽 80/32/16/8 门；混合通道按 15 m 近段遮蔽 32 门。
- 遮蔽是静态模板值，挂在共享距离轴上（`MaskedAxis<Range, Mask>`），三类帧随轴继承；其他卡为 0。落盘仍是全量数据。
- 验证：ChartCore 4/4、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4、FamilyCore 16/16；主程序整编零警告、CTest 8/8、设备生命周期 8/8、8 秒离屏冒烟与基线一致。

## 2026-11-21：验收口径调整（用户定）

- 风速坐标轴由 −60～60 扩为 −90～90 m/s（CDL5、HFNL 的固定轴）。
- CDL5 频率→风速改为分段：0 ≤ f ≤ 200 时 (f−80)/1.29，200 < f ≤ 250 时 (f−330)/1.29；换算到下标域后不是单调表，用 `TableMapping` 交给族基。验收点 28/80/132/184/226 MHz ↔ −40.31/0/40.31/80.62/−80.62 m/s，cdl5 探针已断言。
- 验证：FamilyCore 16/16、ChartCore 4/4、cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序整编零警告、CTest 8/8、设备生命周期 8/8、8 秒离屏冒烟与基线一致。

## 2026-11-21：数据容器迁入绘图库（用户定）

映射改名 `LinearMapping`/`NonLinearMapping` 并放宽为单调（允许相等）；`Spectrum`/`RadialWind`/`CNR`/`VerticalWindProfileUnit` 删除，改用 ChartCore 的 `Grid2D`/`Array1D`/`TimedArray1D`，剖面帧别名 `WindProfileFrame`。ChartCore 不再包含 `DAQFamily/`，FamilyCore 的 DAQ 头改为包含 ChartCore。

- 落盘通道轴改为 `startRange`/`rangeStep`、`startFreq`/`freqStep`、`startWind`/`windStep`（非线性映射写 `ranges`/`freqs`/`winds` 数组），风廓线写 `startHeight`/`heightStep` 或 `heights`；`zeroWindMHz` 不再写。
- FamilyCore CTest 16/16、ChartCore 4/4；cdl5 4/4、Hfnl 1/1、LidarQ 1/1、SimCard 4/4；主程序整编零警告、CTest 8/8、设备生命周期 8/8、8 秒离屏冒烟 stderr 与基线一致。
- 证据：各仓 `abs-build*.log`，主程序 `build/abs-main-build.log`、`build/abs-smoke.err`。

## 2026-11-20：帧直接携带映射，删除 DAQParams（用户定）

`DAQParams` 与帧上的 `params` 删除：距离轴、频率轴都是映射类型，帧模板直接以映射作参数。均匀轴 `UniformMapping<Start, Step, Count>`（覆盖终点由乘加导出）；非均匀轴 `NonUniformMapping<表函数>`（表由 constexpr 函数生成、映射内部静态持有 `std::array<double, N>`）；频率轴只要求是映射（均匀或非均匀）；风速换算由官邸交入的「下标 → 风速」映射完成，族基不认识波长与零风速参考，落盘随之不再写 `zeroWindMHz`。`Spectrum<Range, Frequency>` 带两个映射，`RadialWind<Range>`、`CNR<Range>`、`VerticalWindProfileUnit<Range>` 各一个，`DAQChannel<Range, Frequency>` 持有三帧份额。CDL5 混合通道仍用 `Cdl5::mixedRangeEdges()` 的 421 点表；大表不能按值进类型，否则 QML 元类型注册超出 `/constexpr:steps` 上限（C2131）。

- Windows Release：FamilyCore build-family CTest 16/16；ChartCore build-current CTest 4/4；cdl5、Hfnl、LidarQ、SimCard 官邸独立构建通过，CTest 分别为 4/4、1/1、1/1、4/4；主程序整编零警告、CTest 8/8，8 秒离屏冒烟 stderr 与基线一致；设备生命周期 `build/daq-params-lifecycle` CTest 8/8。
- 证据：各仓 `migrate-build.log`，主程序 `build/migrate-main-build.log`、`build/migrate-smoke.err`。沿用本地源码覆盖，未改远端固定提交；未操作板卡、FPGA 或镜像。
- 顺带修复：`tests/device-lifecycle` 的 `device_lifecycle`、`task_sequences`、`start_replacement` 此前在 `withinTravel` 处失败——2.5.2 收紧协议量程时把预览判据一起带窄。预览应判模型位形域（方位整圈、俯仰 −90°～270°），设备可用行程 0°～180° 仍由协议量程、界面输入范围与 `paramsFor` 判定。McztDevice 恢复预览判据后，`build/daq-params-lifecycle` 重编并 CTest 8/8。

## 2026-11-20：2.5.3 铭辰水平到位容差（用户定）

铭辰水平到位容差为 0.2°，俯仰仍为 0.05°，停稳时间保持。铭辰页面和 FamilyCore 云台收集器专项各 1/1 通过，铭辰回归验证水平偏差 0.19° 可完成驻留、0.21° 不计入驻留，以及俯仰 0.06° 超差重置计时。

Windows 空目录拉取并核对 18 项远端依赖，Release 构建和四设备、三任务、九图页装配探针通过。发行 ZIP 重新解压后离屏启动 8 秒，stderr 无异常。板端未操作，未重复实机任务。

## 2026-11-20：铭辰任务到位回归

目标为水平 180.00°、俯仰 20.00°，随后 9 秒只读检查累计收到 900 帧且全部通过累加和检查。设备回报水平 179.92°～179.93°、俯仰 20.00°，状态字为零。水平误差 0.07°～0.08° 超过原 0.05° 容差。FamilyCore `a097519` 支持逐轴容差，McztDevice `6743569` 将水平设为 0.12°，保留俯仰 0.05° 和原停稳时序。

FamilyCore 云台收集器、铭辰页面专项各 1/1 通过。铭辰回归使用实测角验证停稳完成、水平越界和俯仰越界均不完成、出圈后重新累计。主程序 Release 增量构建成功，本机原入口对应程序离屏运行 8 秒，stderr 无异常。无实机任务复测，公开包尚未更新。

## 2026-11-20：2.5.2 铭辰俯仰与 CDL5 图页顺序（用户定）

铭辰页面 CTest 1/1，验证 0°、90°、180° 的回报和定位编码、扇扫端点以及越顶回显。CDL5 CTest 4/4，核对 6m、15m（混合）、30m 的图页顺序和相应的斜距轴，采集通道和落盘键保持。

Windows 空目录拉取并核对 18 项远端提交，Release 构建和四设备、三任务、九图页装配探针通过。发行 ZIP 重新解压后用干净 PATH 离屏运行 8 秒，stderr 无异常。第三方源码包和 SHA256 清单随版发布。本轮未操作板端。

## 2026-11-20：铭辰 0°～180° 俯仰与越顶回显（用户定）

本地联调使用 FamilyCore `5adca20` 和 McztDevice `8cc4277`。铭辰页面测试 1/1，通过 0°、180° 协议端点、越界拒绝、天顶两侧读数以及非零标定的等价朝向检查。主程序 Release 增量构建和四设备三任务装配探针通过，原入口对应程序离屏运行满 8 秒，无新增 stderr。装配探针存在离屏 QRhi 提示，本轮未做实机转动。公开 2.5.1 和远端依赖固定值保持。

## 2026-11-20：2.5.1 功率谱按实际斜距绘制（用户定）

Windows 干净目录拉取并核对 18 项 GitHub 固定提交，Release 构建通过。ChartCore CTest 4/4、CDL5 4/4，功率谱测试核对斜距标题和轴端点，并确认混合通道在 3585、3600、3660 m 处按实际门距布置曲面。FamilyCore CTest 16/16，包含两种距离网格的保存用例；本机设备生命周期回归 8/8。

发行构建的装配探针通过，核对四设备、三任务和 CDL5 九图页。Windows ZIP 重新解压后，从干净 PATH 离屏启动 8 秒通过，stderr 无新增信息。原启动入口使用同一可执行文件，第三方源码归档和 SHA256 清单同版生成。板端固件与桥接服务沿用现有版本。

## 2026-11-20：CDL5 混合 15 m 通道（用户定）

Windows 使用相邻源码完成 Release 构建。FamilyCore CTest 16/16、ChartCore 4/4、CDL5 3/3。实采旧帧回放得到 240、240、420 门，逐点合成帧回归另外核对了所有门的源槽、3600 m 拼接和风廓线的投影。FamilyCore 保存用例读回均匀和非均匀两种 JSON，检查缺测与真实坐标。

主程序装配探针检查九个图页、混合通道名称、斜距拾取及拼接两侧与末门的真实径向风和 CNR 值，验证风廓线原帧进图。原入口对应的 Release 程序离屏运行满 8 秒，stderr 为空。证据见 `build/mixed-range-final-assembly.log` 和 `build/mixed-range-final-smoke-err.log`。板端沿用四槽协议和当前桥接版本，本次使用先前采到的帧回放。

主程序设备生命周期 CTest 8/8。ChartCore 和 CDL5 的 qmllint 均返回 0，仍报告既有的具体图表调用和具体设备 QObject 类型提示。Linux 专用 CDL5 流水线用例已适配，本轮执行范围为 Windows。

## 2026-11-20：2.5.0 四设备 Windows 测试版

CDL5、铭辰和 FamilyCore 的独立 Release 构建及 CTest 分别通过 3/3、1/1、16/16。CDL5 逐点解码四个槽，拒收旧掩码，交付包两份 1,843,232 字节的仿真帧均回放并生成四路 CNR。铭辰检查定位和扇扫表单范围及双端点有符号编码。主程序生命周期 CTest 8/8。

在空目录 `build/v250-remote` 从 GitHub 拉取并核对 18 个锁定提交，Windows Release 构建成功。装配探针确认四设备、三任务、十二个 CDL5 图页及 60 m 末门 14,340 m 读数。组包目录和 ZIP 重新解压目录分别从干净 PATH 离屏启动 8 秒通过，原启动入口换成同一 2.5.0 可执行文件。第三方源码包和 SHA256 清单同版生成。这些是软件验证，实体板 PS/PL 与云台机械行程尚待实测。

使用发布构建生成的参数检查 Workbench、CDL5、铭辰 QML，三个 qmllint 均返回 0。CDL5 和铭辰输出 QObject 类型识别提示，新增 60 m 风廓线接线与已有三个通道触发相同的提示，四路接线均经装配探针验证。

## 2026-11-20：采集保存根目录使用标准路径（用户定）

用相邻库源码完成 Windows Release 增量构建。FamilyCore、四个采集卡官邸及三个任务官邸 CTest 共 28/28。保存测试从带中文、空格和特殊字符的目录读回功率谱与风廓线 JSON。设备生命周期 CTest 8/8，覆盖界面本地目录快照和禁用保存时的空值。后端边界探针、装配探针、Workbench qmllint 和原入口 8 秒离屏冒烟通过，冒烟 stderr 与基线一致。CDL5 的 Linux 专用 pipeline 用例随签名适配，本轮验证在 Windows 完成。

## 2026-11-20：采集会话目录使用 UTF-8 标准字符串（用户定）

Windows Release 构建通过。FamilyCore 和四个采集卡仓库 CTest 共 25/25，保存测试核对中文会话目录和功率谱、风廓线 JSON 的会话字段。主程序生命周期 CTest 8/8，后端公开头独立编译、装配探针、Workbench qmllint 和原入口 8 秒离屏冒烟均通过。

## 2026-11-20：DAQ 上行进料统一只读 span（用户定）

FamilyCore 的接收处理测试校验 `assemble` 收到 Handle 原始字节地址、长度、NUL 和高位字节。Windows Release 独立构建与 CTest 通过，FamilyCore 16/16、CDL5 3/3、HFNL 1/1、国耀 1/1、SimCardDevice 4/4。后端公开头独立编译及模块边界探针通过。

主程序原入口的 Release 构建、生命周期 CTest 8/8、CDL5 九图页装配均通过。Workbench 的 qmllint 返回 0。原程序离屏运行满 8 秒，stderr 与基线一致。

## 2026-11-20：采集通道规格迁移

用相邻源码覆盖联调 FamilyCore、ChartCore 和四种采集卡官邸。Windows Release 构建通过，独立库 CTest 分别为 FamilyCore 16/16、ChartCore 4/4、CDL5 3/3、HFNL 1/1、国耀 1/1、SimCardDevice 4/4。后端边界与公开头自足编译、风廓线反演和插值探针通过。

主程序生命周期 CTest 8/8。`laser_assembly` 验证九个 6/15/30 m 图页、径向风/CNR 的距离读数和数据接线。原 `build/run_LiDAR_DataACQ.cmd` 对应的 Release 程序离屏运行满 8 秒，stderr 与字体提示基线一致。验证使用软件回放和仿真。

`all_qmllint` 返回 0。按 QML 文件名和诊断文案去重的 29 项提示，均可在此前的 lint 日志中找到。验证日志见原 `build/daq-params-*.log`。

## 工具放在哪里，哪些可以再用

工具工作目录：`C:/Users/lateef_zhou/.codex/lidar-tools/`，由当前维护者独立管理。验证记录位于 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/`。

| 目录 | 用途 |
|---|---|
| `hc` | 每个跟踪头文件独立编译（/W3，非主目标 /W4） |
| `lint` | 使用 CMake 生成的 QML 参数与基线 |
| `smoke` | 真程序离屏 stderr 基线 |
| `sim_probe` | 风场、合成反演、句柄、整链探针（历史参数见归档） |
| 仓库 `tests/wind-profile` | 统一只读帧、真实反演、虚拟插值 |
| `render_probe`、`theme_probe` | 像素渲染与主题事件 |
| `docs_fill` | 总体方五份模板填充器 |
| `docs` | 厂家协议的文本提取 |

旧临时补丁、后台任务日志和缓存源码不进入长期维护资料。工具每次使用以当前源文件和本说明为准。

## 日常验证范围

2026-10-23 用户定：命令改名、QML 接线和薄转发整理这类小改，只需增量构建后执行 8 秒离屏冒烟及 stderr 基线比对。其他改动使用完整四件套，专项按实际风险选择。

在仓库根的 PowerShell 中执行。CMake 路径：`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`。

### 1. Release 整编

```powershell
& $lidarCmake --build build --config Release --clean-first --parallel 4
```

要求成功、/W4 零警告。库头走 external include；qmlcache 仅有源码明确记载的 C4702 局部豁免。

### 2. 单头自足性

```powershell
python "$lidarTools\hc\gen.py"
$lidarHeaderLog = Join-Path $lidarVerifyDir 'headers.txt'
& "$lidarTools\hc\run_mp4.bat" $lidarHeaderLog
python "$lidarTools\hc\report.py" $lidarHeaderLog
```

生成器读取当前 build 的 Release 配置与 git 跟踪的头文件。新增头先加入 Git 索引再生成。

### 3. QML 检查

```powershell
python "$lidarTools\lint\run.py"
```

也可构建 `all_qmllint`。当前要求零警告、零错误。

### 4. 真程序离屏冒烟

设置 PATH 含 Qt/libserialport/Npcap，QT_QPA_PLATFORM=offscreen，启动 Release exe，存活 8 秒后终止，比对 stderr SHA256 与 `smoke/base_err.txt` 基线。缺 Npcap 或 libserialport 时可直接退出且 stderr 空，空日志不表示成功。

## 按改动选探针

| 目标 | 能回答什么 |
|---|---|
| `field_probe` | 时域四型与解析值、起伏统计和复现性 |
| `sim_probe` | 四束合成经过真实反演后是否回到已知风场 |
| `handle_probe` | 两种虚拟句柄的命令与节拍 |
| `chain_probe` | 两台虚拟设备和真 AcqTask 联跑 |
| `barb_probe` | 只有一列时的时间轴是否退化 |
| `color_probe` | 固定色在四种背景的对比度 |
| `render_probe` | 真实图表像素（须 windows 平台） |

## 版本、打包与对外交付

版本唯一源是 CMake 的 project(VERSION)。`scripts/make_dist.ps1`、`scripts/check_dist.ps1`、`scripts/release.ps1` 分别负责组包、独立启动检查、发布。release 会核对版本标签和干净工作树，只有用户要求发布/推送时才运行。

## 文档与汇报

仿真格式与框架说明在仓库 `docs/sim/`。总体五份 Word 产物在 `C:/Users/lateef_zhou/Downloads/LiDAR_DataACQ/总体文档/`。

汇报遵守 10-13 用户要求：单文件 HTML，约五六百字、讲两分钟；听众是非软件背景老师。旧一页 PPT 是历史产物。HTML 成品放 `Downloads/LiDAR_DataACQ/`，业务仓库不存周报。

---

## 2026-11-19：GMB 收包解码统一只读 span（用户定）

FamilyCore 的 GMBDevice 不再把 Handle 输入包装为 QByteArray，型号解码、铭辰上行帧、亚安 Pelco 成帧校验及仿真 POD 解码均接收 std::span<const unsigned char>。Pelco 帧缓存同步改为无符号字节数组。DAQ 输入类型及 HandleCore、DeviceCore 未改。

验证：FamilyCore CTest 16/16；主程序 CTest 8/8，冒烟与基线一致；simonly CTest 11/11，QML lint 返回 0。仅本地提交，不推送。

## 2026-11-20：冻结机制简化（用户定）

HandleCore 和 DeviceCore 的冻结机制（.freeze.json、检查器、Git 钩子、CI 作业）已全部删除，替换为一句话规则：修改须用户显式确认。冻结流程的历史验证记录见[归档](../archive/validation-2026-11-19.md)。

## 2026-11-18：HandleCore 依赖内容名统一（用户定）

DeviceCore 的 FetchContent 声明与加载统一使用 lidar_handle_core。验证：DeviceCore CTest 4/4、主程序增量构建通过、冒烟一致。固定提交未改。

## 2026-11-18：Device 空令牌与看门狗注释收尾（用户定）

纠正 DeviceBase.h 两处注释。仅修改源码注释及说明；差异检查确认可执行代码未变。

## 2026-11-18：等待器请求类型约束与构造验证（用户定）

AwaitableDevice 增加 Request 非引用约束；AwaiterBase 构造删除 noexcept，单设备 RunAwaiter 改为 emplace_back。验证：DeviceCore CTest 4/4（含新增正反例）、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-18：DeviceCore 多项测试验证

批量请求复制次数、等待器逐项构造故障、跨轮成功结果非空断言、跨轮回调与已完成设备促停、协程失败回报与结果份额、完成交付与进料撤单、模板资源与收包生命周期、现行说明与历史归档整理、测试入口与 CI 依赖整理、Linux 构建说明纠正——各条目验证细节见[归档](../archive/validation-2026-11-19.md)第 133-298 行。

## 2026-11-17：占用者名称改为标准字符串（用户定）

DeviceBase::holder 返回 optional<std::string>，DeviceLock 和 LockRequest 统一为 UTF-8 标准字符串。验证：DeviceCore 2/2、FamilyCore 15/15、Rayshining 9/9、TCM232 1/1、SimCard 4/4、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-17：onStream 与 onData 统一只读 span（用户定）

Device::onStream 输入改为 std::span<const unsigned char>，删除 Device 层 QByteArray 适配。验证：DeviceCore 2/2、FamilyCore 15/15（含 processing_contract 新增二进制输入检查）、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-17：Collector 命令集合统一为 vector（用户定）

Collector::buildStart/buildStop 统一按值返回 std::vector<std::vector<unsigned char>>。验证：DeviceCore 2/2、FamilyCore 15/15、七个型号独立构建通过、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-17：Device 验锁发送直接接收 vector（用户定）

Device::send 改为 const vector&，通过 canEngage 后直接调用 HandleT::send。验证：DeviceCore 2/2、HandleCore 1/1、四个型号独立构建通过、主程序增量通过、qmllint 0、冒烟一致。

## 2026-11-17：铭辰速度编辑只改 QML 草稿（用户定）

McztControl 删除速度编辑时的占用检查。验证：McztDevice CTest 1/1、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-17：虚拟转台速度随定位提交（用户定）

速度编辑只更新 QML 草稿，paramsFor 保存两轴速度。验证：SimGimbalDevice CTest 3/3、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-17：设备父对象沿构造链传递（用户定）

两个 Device 模板在初始化列表直接调用 HandleT(parent)。验证：各库 CTest 共 55/55、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-17：锁名称借用与进料校验边界（用户定）

DeviceLock::holder 仅从左值借出。验证：DeviceCore CTest 2/2、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-17：Collector 参数约束收紧（用户定）

Collector 模板入口禁止引用类型 ParamsT。验证：DeviceCore CTest 2/2、主程序增量通过、qmllint 0、冒烟一致。

## 2026-11-17：DeviceBase 名称使用标准字符串（用户定）

设备名称构造参数使用 const std::string&。验证：各库独立构建通过、主程序 CTest 8/8、qmllint 0、冒烟一致。

## 2026-11-14 及更早

见[归档](../archive/validation-2026-11-19.md)。包含 DAQ 静态帧、族模型双入口、Handle 收发视图统一、发送/接收裁决、DAQ 静态帧与边界、族模型与算法归属、DeviceCore 与 FamilyCore 边界、删除 WindField、风廓线传输、对象分类与跨库大数组传输、3D 绘图、CDL5 三门宽、温控/激光/网口各设备接入、任务编排等全部历史验证记录。
