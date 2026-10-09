# LiDAR_DataACQ —— 给 Claude 的项目上下文

本文件是跨会话的交接材料：开发已从桌面端迁到云端会话，桌面端对话记录已清理，
以后新会话的上下文只靠本文件 + 代码内注释 + 提交说明三样。**改了决策就改这里。**

## 项目一句话

Qt 6 / QML + VTK 的激光雷达采集与显示程序。头文件为主（header-only 风格），
`include/` 按层分夹：`Algorithm/`（几何、风反演）、`Chart/`（自绘 2D 图 + VTK 3D 谱图）、
`Device/`（采集卡族 DAQ、云台族 GMB）、`Workbench/`（页面与分区）、`Handle/`、`Base/`。
构建开了 `QT_NO_KEYWORDS`（用 `Q_EMIT` / `Q_SIGNALS` / `Q_SLOTS`）。

## 协作方式（用户定）

- 决策由用户拍板。已定的事在代码注释里会标「用户定」，提交说明标题末尾带「（用户定）」。
  **不要重开已定的决策**；要推翻，先把理由摆给用户。
- 提交说明用中文，`type(scope): 一句话标题`，正文分点写"改了什么、为什么"，末尾
  `验证同上` 一类的验证说明。
- 注释写"现状与理由"，不写改名历史、不抄数字常量；历史归提交说明。
- 仓库规矩（在代码注释里反复出现）：不开 `friend`；基类 `protected` 只放 const 数据
  （`QuickChartItem` 的两根轴与 `DAQCollector::buf_` 是明示例外）；没有调用者的公开口不留。
- QML 文件**不写 `import Lidar`**（2026-10-08 用户定）：全部 QML 同属 `qt_add_qml_module` 的 Lidar 模块，Qt 对所属模块隐式导入，
  资源又压平在一个目录，Theme 单例与 BeamCompass 也在其中。qmllint 只认 CMake 生成的配置（`--target all_qmllint`，或
  `qmllint @build/.rcc/qmllint/LiDAR_DataACQ.rsp`，带 `--resource`）；裸 `qmllint -I build` 不知道压平、会误报找不到类型。
- **qmllint 纳入日常验证**（2026-10-08 用户定）：基线只剩 Workbench.qml 的 3 条 missing-property（`workbench` 是 C++ 注入的
  上下文对象，lint 只知道它是 QObject，认了），其余零警告。嵌套组件（inline component / delegate）引用外层 id 的文件写
  `pragma ComponentBehavior: Bound`，delegate 的模型数据一律 `required property`；delegate 里的属性在嵌套组件里要按 id 限定。
- 云端会话：每轮改完即 commit + push 到工作分支；合并到 `master` 由用户说了算。

## 绘图模块：已敲定、已核实的事（2026-10-04 全部按代码逐点复核过）

- **单位体系**：底座 `QuickChartItem` 对 double 只做比例运算，不解析；解析全在子类的
  `ticks* / bounds* / fullSpan* / hoverProbe` 里。各图口径：
  - 角度图：横轴 epoch 秒（`GMBDevice::onStream` 从 RxTime 转一次），纵轴度，恒定 0～360。
  - 风羽图：横轴 epoch 秒（`WindBarbChart::appendColumn` 转一次），纵轴米
    （`WindProfile::Result.high`，每列自带高度网格）。
  - 剖面图：横轴值域（m/s、dB），纵轴**门格** [0, rowCount)，刻度文字经 `ChartTicks::decimal`
    的仿射换成斜距米，悬停按门走 `RangeGate::rangeOf`。
  - 门 → 斜距只在 `RangeGate::rangeOf`（(k+1)·门距）；门距常量只在各卡的 `*Config::*DBinDist`。
  - 结论：**已统一，没有遗留换算要整理。**
- **时间来源只有两处**（2026-10-08 用户定）：收集器的盖章（真正生成它的是 SerialHandle / PcapHandle 的到料时刻）与协程的
  会话时刻（会话目录名、任务开始时刻）。绘图与落盘都不自己取时刻：风廓线进图与落盘统一用末束帧时刻，谱 / 径向风落盘用帧时刻，
  角度图首点到来前只放占位区间、不画时间刻度；任务页的"运行自"读协程的会话时刻。日志条目的时刻是日志的事，不在此列。
- **风廓线高度 = 斜距 × sin(高度角)**（`WindProfile.h`），与设计矩阵竖直分量同口径。
  历史里从未有过 cos 版本，别再怀疑。
- **缩放 / 平移的落口只有三个**（2026-10-09，按待办重构）：`showView` 直接重绘（拖动、复位，用户的手压过未走完的过渡）、
  `glideToView` 平滑重绘（滚轮，目标一次算定）、`reconcile` 原地重钳（数据更新 / 窗口拉伸，过渡中不打断、只连目标一起重钳）；
  钳位只有 `clampView` 一道。**滚轮从目标视口起算**（过渡中显示值还在半路，目标已到位）：连滚不再比慢滚缩得少，
  单轴滚轮不再取消另一根轴的剩余行程。过渡动画三张图同一套、没有开关（原 `animateZoom` 已删）；风羽图开着动画是
  09-25 实机看过后用户定。
- 分桶：2 的幂、锚绝对零点；界 = 数据范围外扩到整桶；跨度上限问"满视口"界宽，一趟不迭代
  （细节见 `QuickChartItem.h` 的长注，那是权威）。
- `LidarQConfig::DBinDist` / `Freq2WsSlope` = 1 是占位，待实测回填（已知，不是 bug）。
- **主题**（2026-10-08 用户定"治本要监听事件"）：Windows 切换深浅色时 Qt 会把变化以 palette 事件发到每个 Item
  （探针实测：`Qt.styleHints.colorSchemeChanged` → 窗口 → 各 Item 的 `palette.changed`）。图表**自己读自己的调色板**并接
  `paletteChanged`（`QuickChartItem::syncPalette` / `Spec3DItem::syncPalette`，QQuickPalette 经属性系统读）。**照 Qt 自己的 Item
  做**：构造里读一次把调色板立起来，换父项 / 进窗口 / 应用调色板变的重继承全由 Qt 送到 paletteChanged（它在首次建调色板时
  接了 parentChanged / windowChanged，见 qquickpaletteproviderprivatebase_p.h），本类不另判时机；收到即更新颜色状态并请求
  重绘，不走数据那套懒更新（真不真画由 Qt / VTK 的渲染按可见性定）。QML 不推色、C++ 不存颜色事实。曲线色仍是固定色，归不归 Theme 待裁定。
- **3D 谱图量程上界 = 最后一档下标**（维度 − 1，2026-10-08 用户定），维度只用于面板尺寸与零谱大小。
- **隐藏页补画**在 StackLayout 宿主下已实测成立（渲染探针：链真头文件、grabWindow 比帧；须在 windows 平台跑，
  offscreen 平台只有 software 场景图、几何节点画不出来）。

## 云台角度定义（2026-10-08 用户定，两台实测）

- 数据链以各型号词典（`*Vocab`）的角↔码四个函数为界：**Code2Angle 之上（meta / 官邸 / 任务 / 界面 / 行程限位）全是
  本机模型的角**（`PanTiltModel`：俯仰零点在水平、抬头为正；窗写在关节上：水平 [0, 360)、俯仰 [−180, 180)）；**Angle2Code 之下只是
  报文**，没有"角"的意思。厂家自己的角度定义不出现在代码里，只隐含在那四个函数的算式里，争取一个函数直接到本机角。
- **模型准入是整圈**（2026-10-08 用户定）：`WorldModel` / `PanTiltModel` 构造收任意实数，各轴绕一圈折回、不坍缩——
  (130, 120, 0) 与 (310, 60, 180) 是同一朝向的两个位形，都合法；`Joint` 没有范围、只有**窗**（写在关节上：方位 / 水平
  [0, 360)，高度 / 横滚 / 俯仰 [−180, 180)，作动值进门折进窗，读口与界面用同一张窗、中间无换算），设备行程只在官邸。
  世界角三个方向的输入框都收整圈，上下限在 QML 里写死（方位 0～360，高度 / 横滚 −180～180），C++ 不再有
  `azimuthMin()` 那一族口；反解的输出（方位 [0, 360)、高度 [−90, 90]、翻滚 [−180, 180)）就是 `intrinsicXYZ` 的值域
  进了关节的窗，不另立常量。
- 判到位比的是**位形**不是朝向（2026-10-08 用户定）：`GimbalModel::distance` 逐轴圆周差取最大，每根关节都得到位；
  收集器的目标是 `PanTiltModel`。上行链路里经 SO3 的换算只有 `worldOf`（角度图、交付给采集卡的世界朝向）：朝向精确，
  但表示取典范窗，俯仰过 90° 时世界方位跳 180°、高度折回；判到位不经它。**`worldOf` / `gimbalOf` 是终态**（2026-10-08 用户定
  维持现状）：地基在中间，SO3 绕不开；交给采集卡的载体是 `WorldModel`（参考系由类型钉住，下游只读方位、高度，分毫不丢），
  不换成方向矢量。实测位形从不经 SO3 回到位形，全仓没有会丢关节量的链路。
- 反解 `fromOrientation`（两台模型）**恒有解、按值返回、都走 `intrinsicXYZ`**（2026-10-08 用户定）：三轴双解靠高度
  ±90° 那一刀收成唯一，两极多解折第三轴进第一轴；双轴模型**忽略目标翻滚**、截前两个分量（取 |俯仰| ≤ 90° 那支，推翻
  09-15 的"按剩余翻滚选支"）。下游没有"解不出位形"的分支，计划里只剩"超出本台行程"一种空。
- 铭辰 MCZT46：本机俯仰角 = 90° − 码/100（实测：上报 9000 时平视、0 时仰视），绕一圈折回归模型构造；方位 = 码/100。
  行程 −2～92（本机定义；码域 −200～9200 换算后正好也是这段）。扇扫起止角各自换算、不调换顺序，伺服挑不挑顺序待实机证实。
- 视强（Pelco-D 3081）：俯仰码 = (36000 − 角×100) % 36000、方位码 = 角×100；0 = 平视、抬头为正，实测行程 0～90（说明书的
  ±45° 是同一段 90° 行程、原点摆在中间，原点由 107 号预置位定）。厂家是标准 Pelco-D：0x03 设置、0x07 调用、0x05 删除预置位；
  200 号设置 = 实时回传、调用 = 查询回传；211 号设置 = 关自检、调用 = 开自检。
- 厂家文档在仓库 `docs/sqaf/`（《PelcoD云台指令.doc》《增强版3081说明书.pdf》）与 `docs/mczt/`（《MCZT46通讯协议.doc》）。

## 主线封存（2026-10-09，用户定：先分岔去做一周内交付的项目功能，之后回来接主线）

- **封存点**：标签 `mainline-seal-2026-10-09`（打在本节这一笔上），工作树干净；本地领先 origin 的提交未 push（push 只在用户明说时做）。
- **封存时主线刚做完的**：10-03 盘查的裁定清单 1～15 全部走完；云台角度定义重做（上面那一节）；QML 不写 `import Lidar`、
  qmllint 纳入验证并清零；缩放流程三落口重构（29a01f6）。
- **回来后按这个顺序接**：
  1. 过渡动画换 `QVariantAnimation`（已分析、用户倾向换、未动手）：动的值用视口矩形 `QRectF`（x 区间 × y 区间，Qt 自带插值），
     `stop()` 再 `start()` 重起一段（对运行中的动画 `start()` 是空操作；中途 `stop()` 不发 `finished`），过渡中改目标用 `setEndValue`，
     `finished` 接 `reconcile`；删节拍 / 流逝计时 / `timerEvent` / `fromX_ toX_` 四组轴。好处：与场景图渲染循环同节拍，拍频消失。
  2. 实机滚一滚看缩放观感（29a01f6 之后没在真机看过）。
  3. 待办：剩余时间钟问题（桌面端讨论过、细节未迁过来，开工前请用户重述现象与期望）。
  4. 小项待裁定：曲线色归不归 Theme；剖面图纵轴标题「距离 (m)」；铭辰扇扫起止顺序、视强自检开关待实机证实。
- **验证四件套**（每笔都跑）：Release 整编 /W4 零警告；55 个单头 TU（PowerShell 起 `run_mp.bat`，先删 out.txt）；离屏冒烟 8 秒
  stderr 与基线逐字节比；qmllint 按基线。工具与跑法在 `~/.claude/lidar-tools/`（README）。
- **分岔的功能**若直接在 `master` 上做，主线议程照本节接着走即可；若开在别的分支，回到 `master` 就是封存点之后的主线。

## 数字样机仿真（分岔，2026-10-09 起；主线封存见上一节）

- **来由与边界**：王冲、赵罡看过总体的五份模板后定"做仿真软件"，任务给周涛；会议纪要定"虚拟风场 + 虚拟探测器、
  输出标准功率谱、有模有样"。**本轮只在现有软件里做仿真链路与数据样例**；Docker 化、平台接口、总数据库对接另议，
  框架文档里写明这条边界。总体那边我们是一台"传感类数字化装备"，文档只填自己那几节，接口说明照他们"编号 / 字段 / 样例"的格式。
- **结构（用户定）**，依赖方向自上而下、无环：Algorithm/Sim（风场、正向模型、电机运动模型，纯值类与纯函数）←
  Device/Handle 两个具体虚拟句柄（时钟 + 状态，命令字节进、回报字节出；继承 Handle 模板是 HandleLike 概念的硬要求，
  具体句柄非模板、带 Q_OBJECT、connectionChanged 以信号覆写）← Device/GMB/Sim、Device/DAQ/Sim 两个官邸 ← DeviceHub。
  虚拟卡不认识虚拟云台：**角度经现成的任务链到 consume**（任务从云台斗读实测位形、worldOf 换世界朝向、交给卡），
  所以**虚拟卡的正向模型住它的 worker**，句柄只是一只钟（收累积时长、到点吐一帧只带帧号与时刻的字节）；
  **虚拟云台的运动模型住句柄**（收目标位形、按速度推进、按节拍回报，判到位 / 驻留 / 角度图全走族的常态灶）。
  虚拟卡的连接 = 选风场源；设备页单卡测试没有角度时按宪法里的固定指向（竖直向上）合成，指向不上页面
  （10-09 用户定：效仿真卡——真卡的测试采集软件也不知道指向）。虚拟卡按**国耀 450×200** 的几何合成，
  复用它的收集器 / worker 尾巴 / 常量；官邸与句柄之间的私有协议只是"启动命令携带目标位形或累积时长"，不复刻厂家报文。
- **Algorithm/Sim 已落地**（`WindField` / `LidarForward` / `GimbalMotion`，探针验过）：风场定常、水平均匀、按高度分层，
  层间按 ENU 分量线性插值（匀强 / 线性剪切 / 分层三个具名构造口；风向是气象来向，u = −s·sin dir、v = −s·cos dir，
  与 WindProfile 的 hDir 互逆）。正向模型逐门：R = rangeOf(k)、z = R·sin el、d 同设计矩阵那一行、v_r = wind(z)·d；
  频点 x₀ = (v_r − intercept)/slope；谱 = 噪声底 + 高斯峰，A 由目标 CNR 按 RadialWind 的定义反解；噪声 1/√N 乘性；
  CNR(R) = 1 km 处的值 − 20·lg(R/1km) − 双程消光 + 近场重叠函数 10·lg(1 − e^{−(R/R_ov)²}) − 环境折减
  （没有重叠函数近场谱峰会顶到 16 位计数上限，探针实测）。环境折减 = 温度在舒适区外每度折若干 dB，**声明了假设的模型，
  不是实测**（用户定）；效果是有效探测距离缩短。运动模型 `GimbalMotion`：两轴各按限速**匀速**趋近、每轴圆周短程、
  到点即停（10-09 用户定"底层从简"，梯形加减速段删了）；`halt` = 目标钉在当前位形。
- **设备栈已落地**（38d9ddc 句柄、4f9e7ce 官邸）：`Device/Handle/SimGimbalHandle.h`（命令槽 + 条件变量唤醒的虚拟电机，
  按节拍回报位形）、`SimCardHandle.h`（一只钟：收累积秒数，到点吐一张收据 = 帧号 + 累积秒数）；`Device/GMB/Sim/`（宪法 +
  词汇 + 官邸 + 两份 .qml；两轴限速住官邸，写口验锁发 taskSettingChanged）；`Device/DAQ/Sim/`（SimCardRunSide 宪法 +
  一次收齐的收集器、WindFieldSource 页面可编辑的风场源、SimCardWorker 收据 → 合成 → 与 LidarQWorker 同一条尾巴、落盘标签
  "SIM"、SimCardDevice 官邸 + 三份 .qml）。**场景是快照**：风场 / 探测器 / 环境折减住官邸，每改一次整份经队列投给
  worker（与投帧同一条路，先投先到），worker 线程只读自己那份无锁；随机源住 worker、固定种子可复现。**场景不是设备设置**
  （用户定口径：真机跑着大气也在变）：改了不验锁、不发 taskSettingChanged。单卡测试 pose 为空时按固定指向竖直向上合成，
  但进风廓线环仍记空（族级口径）。DeviceHub 挂七台：云台 {视强, 铭辰, 虚拟}、采集卡 {国实, 国耀 450, 国耀 640, 虚拟}。
- **探针** `~/.claude/lidar-tools/sim_probe/`（CMake，build 在 %TEMP%\lidar_sp_build，三个目标）：`sim_probe` 四束合成 → 真反演 →
  与真值比；`handle_probe` 两个句柄的命令响应与节拍；`chain_probe` **两台虚拟官邸 + 真 AcqTask 联跑**（离屏，循环四轴
  0/90/180/270°、高度角 60°，落盘到临时目录后读 Windprofile/SIM_*.txt 与真值逐门比，顺带数 Rawspec / Radialwind 文件、查
  Vrsim/CNRsim 键名；参数 `<秒数> <累积秒>`，跑前 PATH 加 Qt / VTK / libserialport / System32\Npcap 的 bin）。
  链探针基准（默认场景：匀强 10 m/s 自 270°，累积 2 s，云台两轴限速 120°/s）：48 s 出 3 份风廓线，CNR ≥ −10 dB
  的 66 门（斜距到 3960 m）内风速 RMS 0.36～0.46 m/s、风向最大 6～8.5°；累积 1 s 时 RMS 0.5～0.7 m/s、风向最大可到 15°
  （噪声随 1/√N，不是 bug）。sim_probe 基准基准（450×200、门距 60 m、1 km CNR 10 dB、消光 2 dB/km、重叠 500 m、底 50、σ 3 bin、N 100）：模型 CNR ≥ −10 dB
  的门内风速误差 ≤ 0.7 m/s、风向 ≤ 4°、w ≤ 0.3 m/s；反演到 −18 dB 仍对、−22 dB 以下崩；55 ℃ 折 7.5 dB 把有效斜距
  3960 m → 2400 m。**已知**：反演链对纯噪声门不设 CNR 门限，远端门会给出荒唐值（真机同理），待裁定要不要在 RadialWind 加门限。
- **离屏冒烟的 PATH**（10-09 实测）：exe 直接依赖 wpcap.dll（在 `C:\Windows\System32\Npcap`，不在默认 PATH）与 libserialport，
  缺一个就 STATUS_DLL_NOT_FOUND（退出码 −1073741515）且 stderr 全空；`build/run_LiDAR_DataACQ.cmd` 只挂 CMAKE_PREFIX_PATH 下的 bin。
- **格式说明已写**（`docs/sim/数据格式说明.md`，v0.1）：按总体开发文档模板 8.1.X 的条目格式，四组输入（SIM-IN-01～04）、
  三类输出（SIM-OUT-01～03）、命名规则、正常 / 异常样例、精度表；样例数据一套在
  `C:\Users\lateef_zhou\Downloads\LiDAR_DataACQ\数字样机数据样例\`（chain_probe 第三参给目录即落到那儿且不删）。
  写它时顺手修了一处主线 bug：`toQDateTime` 用的 `fromStdTimePoint` 交出的是 UTC 表示，落盘文件名与 JSON 时刻曾比会话目录
  （本机时区）早 8 小时，现统一本机时区（时刻本身不变，只换表示；真卡同受益）。
- **框架文档已写**（`docs/sim/数字样机框架文档.md`，v0.1）：目的与边界（交付 / 另议表）、链路图、六要素（设计文档 3.3）、
  组成与模型（风场 / 云台 / 探测器 / 处理链）与简化假设清单（含细化路径）、软件实现（开发文档 3.3.X：对象类表、行为与状态、
  关键代码、实现状态）、输入输出一览、三级探针验证结果、敏感性与适用范围、边界与后续（Docker 要无界面入口 + Linux 构建且
  镜像不带 Npcap；平台接口报文化；标定回填；环境模型实测；CNR 门限待裁定）。
- **一页 PPT 已做**：`C:\Users\lateef_zhou\Downloads\LiDAR_DataACQ\数字样机仿真框架_一页.pptx`（16:9 一页：四列链路——场景参数 /
  虚拟设备 / 处理链 / 输出，底部验证数字与交付边界）。生成脚本 `~/.claude/lidar-tools/sim_ppt/make_onepager.py`（python-pptx，
  本机没有 node；校验用 pptx 技能 validate.py，渲染走 PowerPoint COM），改内容改脚本重生成。
- **下一步**：实机看两台虚拟设备的页面与任务页联跑的观感；三份交付物（格式说明、框架文档、PPT）等赵罡向总体方确认后按反馈改。待裁定：RadialWind 对纯噪声门不设 CNR 门限（远端门出荒唐值，真机同理，格式说明里按"使用者按 CNR 筛选"写）；
  "采样算法"怎么描述（用户说后面复盘）。

## 待办（按用户议程，未开工）

1. 见上面「主线封存」一节的顺序。

## 分支

- 工作分支 `master-bkfu69`；2026-10-04 已快进合并到 `master`（用户定）。
