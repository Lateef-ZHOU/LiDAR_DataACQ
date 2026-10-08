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
- **风羽图缩放动画开着**（不覆写 `animateZoom`），09-25 实机看过后用户定。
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

## 待办（按用户议程，未开工）

1. **缩放流程与动画重构**（`QuickChartItem.h` 的 `animateZoom` 与 `wheelEvent` 注释已记下要点）：
   - 连滚时按上一次的**目标**累积，而不是按当前显示区间算（现在连滚比慢滚缩得少、单轴滚轮会
     取消另一根轴的剩余行程）；
   - 拆成"直接重绘 / 平滑重绘"两个口，钳位统一走一处；
   - `animateZoom` 现无覆写者，随重构一并去掉。
2. **剩余时间钟问题**：桌面端讨论过、细节未迁过来。开工前请用户重述一遍现象与期望。

## 分支

- 工作分支 `master-bkfu69`；2026-10-04 已快进合并到 `master`（用户定）。
