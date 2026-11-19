# Qt Graphs 对现有 3D 谱图的功能核对

**历史核对（2026-10-18 标明范围）**：本页比较的是已删除的 VTK 实现与 Qt Graphs，正文中的“当前”指研究时的 VTK 基线，不是现行程序。项目现已采用 QRhi、移除 VTK；现行行为见[共享绘图库](../../prototypes/rhi-spectrum/README.md)。本页不再承担待办或验收清单职责。

**需求范围已更新（2026-10-17 用户定）**：用户明确无需复刻 VTK 外观，只强制基本高度面、Z 范围钳值、无 Roll 旋转与缩放，配色可以固定。本文保留对旧实现的事实核查；其中平移范围、外边选轴、VTK 字体布局等不再是准入门槛。当前需求与修正后的成本判断以[最小需求比较](3d-graphs-vs-qrhi.md)为准。以下“保持现状”表示旧功能对照，不表示用户仍要求全部保留。

2026-10-17。用户当时要求先逐项核对钳值平顶、坐标与刻度、相机操作、隐藏恢复，不写实现代码。基线是 Git `8fe18e7` 中的 `Spec3DChart.h`、`Spec3DView.qml`、常驻页面的 `Workbench.qml`，候选版本为 Qt Graphs **6.11.2**。结论来自代码与官方接口核查，未运行 Graphs 原型；“可实现”不表示性能、观感或恢复已经实测通过。[两案成本](3d-graphs-vs-qrhi.md)和[总表](3d-rendering-options.md)同样按历史研究资料保留。

## 结论与分类

Graphs 能承接现有规则高度面和常用图表能力。保持业务语义所需的主要适配是显示数据钳值、选区内高度量程、输入映射和隐藏页门控。公开相机接口的平移范围、内置坐标盒的排布与文字表现，是不能直接承诺与 VTK 完全一致的部分。

| 项目 | 判定 | 本项目所需工作或限制 |
|---|---|---|
| 规则曲面、按高度着色、关闭光照 | 直接配置 | Surface3DSeries、RangeGradient、Unshaded；关闭当前不需要的选点/切片与曲面线框 |
| 超上限平顶、低于下限抬底 | 数据适配 | 先钳显示顶点，不能只缩轴范围；原始谱不变 |
| 固定功率范围与固定色标范围 | 直接配置 + 参数适配 | 固定高度轴 min/max，渐变跟轴范围走；固定范围时不能按每帧峰值重新铺满色带 |
| 功率范围两端相等 = 不钳、自适应 | 业务适配 | Graphs 不认识这个哨兵；由本项目解析后再设置合法范围 |
| 频点/距离门范围，两端相等 = 全幅 | 接口具备 + 业务适配 | 对应 X/Z 轴；端点含义、方向和全幅规则由适配层保持 |
| 自适应高度只看选中区域 | 业务适配 | 内置自动量程扫描整个 series；本项目计算选区 min/max 并设置高度轴 |
| 零谱/恒值谱保持最小跨度 1 | 业务适配 | 本项目使用 [lo, lo+1]；Graphs 高度自动范围对恒值默认向两侧各扩 1 |
| 固定盒子比例、标题、数值刻度、主网格 | 直接配置 | 两个比例参数与 Value3DAxis/GraphsTheme；不能照抄轴名和 VTK 参数值 |
| 整数门号/漂亮刻度及特定文字格式 | 可能需要 formatter | 固定等分不等于 VTK 自动刻度；有公开扩展口，不必自绘全部文字 |
| VTK 外边轴、远侧网格、屏幕文字的精确观感 | 有限制、待视觉验收 | Graphs 有自己的随视角布局，但没有 CubeAxesActor 的同名等价策略开关 |
| 常规无翻滚旋转、滚轮缩放 | 直接能力 + 输入适配 | 默认按钮和缩放手感不同；旋转上下限、缩放范围可设 |
| 中键平移/Shift+左键平移、右键拖动缩放 | 输入适配；平移存在边界 | 需自定义手势；cameraTargetPosition 各分量被限制在 [-1,1]，不能承诺无限平移 |
| 常驻页隐藏、回来显示最新谱并保持视角 | 框架具备 + 保留现有策略 | Graphs 跳过隐藏时同步；应用仍应只存最新帧，恢复补交一次 |
| 最小化/场景图资源释放后恢复 | 框架负责 GPU 重建，待实测 | 不等于普通切页；数据、范围、色图、相机必须仍有可恢复状态 |

## 1. 钳值平顶与量程

当前链路先对显示标量逐点钳值，再把钳后的值同时用于高度和颜色。例如原始值 20、80、150，范围设成 30～100，显示值是 30、80、100。高端形成平顶，低端形成平底；算法与落盘仍持有原始谱。范围两端相等时完全不钳。

Graphs 的高度轴界不是钳值接口。6.11.2 的 `surface.frag` 对越出高度界的片元执行丢弃；`cutoffMargin` 只改变裁切容差。只设置轴上限会裁掉越界区域，不会自动补平顶。`shading: Flat` 改的是三角形法线和光照，也不是把谱峰钳平；`DrawFilledSurface` 的侧面填充同样不能代替该业务变换。[曲面着色器](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/engine/shaders/surface.frag#L8-L38)、[曲面顶点处理](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/engine/shaders/surface.vert)

适配可以在已有的“原始谱 → Graphs 点阵”循环中完成：先按整数口径钳值，再生成 `(频点, 显示功率, 距离门)`。无需定制 Graphs 着色器。改功率范围或新谱到达时更新显示点阵，这是 O(当前交付点数) 的 CPU 工作；可合并到数据转换，不能称零成本。把业务钳值塞进轴 formatter 的 positionAt 虽可能改变映射，但会混淆轴换算、选点与数据含义，本轮不建议这样做。

功率固定范围对应 Graphs 的 **Y 轴**，频点对应 X，距离门对应 Z。高度轴固定 min/max、series 使用 `RangeGradient`，使同一功率在不同帧中对应同一高度和颜色。`lightingMode: Unshaded` 是现成接口，能承接当前 VTK 的 `LightingOff()`；原有七种色图的控制点可转为渐变。渐变插值、色彩管理与抗锯齿的最终像素仍需对比，不能保证逐像素一致。[光照模式](https://doc.qt.io/qt-6.11/qabstract3dseries.html#LightingMode-enum)、[series 属性](https://doc.qt.io/qt-6.11/qml-qtgraphs-surface3dseries.html)

这里发现两项容易漏掉的业务差异：

- **局部自适应**：当前 VTK 先裁频点/距离门，再求曲面高度界。Graphs 的 `QSurfaceDataProxyPrivate::limitValues()` 扫描整个点阵，不按 X/Z 可视选区过滤。若把整帧放入 series，仅缩小 X/Z 轴，远处已隐藏的高峰仍会拉高自动高度界。保持现状的办法是自行求选区内 min/max，关闭内置高度自动范围并设置结果；另一办法是只交裁后的点阵，但改变选区就要重新组织点阵，两者成本不同。[范围扫描源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/data/qsurfacedataproxy.cpp#L536-L574)
- **零谱/恒值谱**：当前把不足 1 的跨度向上补到 1，因此零谱为 [0,1]。Graphs 自动高度范围在 min=max 时默认扩为 [value−1,value+1]，零谱会落到盒子中间。要保持当前含义，应由业务层统一计算范围，也不能把“用户输入两端相等”直接交给 Graphs 当一个零宽轴。[自动范围源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphssurface.cpp#L438-L545)

精度边界也要保留：Graphs 的点坐标与轴范围用 float，不能准确表示全部 quint64 计数。原始谱和文件继续保留整数；若要观察很大基数上的细小差异，需要先在高精度/整数域做相对化，再把显示坐标交给 Graphs，刻度由 formatter 映回真实值。旧 VTK 的 double/GPU 路径也不是全 uint64 精确显示，不能把两者都当成无损整数渲染器。这是显示精度验收项，未据此改变数据链。

## 2. 坐标轴、刻度和外观

当前三轴标题是 `Frequency / Distance / Intensity`，前两轴仍是频点与距离门下标；没有在此图换算成 Hz 或米。保留这个语义不需要引入 2D 剖面图的“斜距 (m)”规则。

Graphs 支持三根 Value3DAxis 的 min/max、reversed、标题、数字格式、主分段和子分段。`subSegmentCount=1` 没有中间子网格，可对应当前关闭次刻度的效果。范围端点仍由本项目解析：频点或距离门两端相等代表全幅，最大值是维度−1。Graphs 在 X/Z 轴界内选取 sampleSpace；整数边界、轴方向、cutoffMargin 与选区端点纳入后续图像核对。[Value3DAxis](https://doc.qt.io/qt-6.11/qml-qtgraphs-value3daxis.html)、[sampleSpace 源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphssurface.cpp#L1405-L1515)

当前可绘盒子长宽高是 1:1:0.75。映射到 Graphs 后设置 `horizontalAspectRatio=1`、`aspectRatio=4/3` 可保持这个几何比例；默认 horizontalAspectRatio=0 会按轴数值跨度改变横向比例，不能直接沿用默认。此处只指绘图区比例，背景留白、相机距离和标签占位另算。[比例计算源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphssurface.cpp#L1278-L1328)

刻度有两层成本：

1. **基本数值刻度直接可用**。segmentCount、labelFormat 足够控制等分数和数字样式，默认 segmentCount 为 5。
2. **刻度值选择需要适配时，有公开 formatter 扩展口**。例如范围 0～199 分成五段，内部分界是 39.8、79.6 等；只把标签四舍五入不能把实际刻度变成整数。需要整门刻度、漂亮步长或单位仿射显示时，可实现 QValue3DAxisFormatter，提供位置与文字。直接设置 Value3DAxis.labels 无效。当前 VTK 的 3D 刻度由 VTK 自动生成，没有使用本项目 2D ChartTicks；复用 ChartTicks 是可选实现方案，不是既有三维刻度必须保持的算法。[formatter 扩展接口](https://doc.qt.io/qt-6.11/qvalue3daxisformatter.html)、[默认等分实现](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/axis/qvalue3daxisformatter.cpp#L494-L532)

主题、标签字体/颜色、背景和主网格颜色有现成属性。宽网格要注意：`theme.grid.mainWidth` 在 3D 中只对 `gridLineType=Shader` 生效，不能以 Geometry 网格下设宽度就当已满足。仍由 C++ 图表读取自身 palette 并同步主题，遵守现有“QML 不推颜色事实”的约定。[GraphsTheme](https://doc.qt.io/qt-6.11/qml-qtgraphs-graphstheme.html)

内置布局与 VTK 有明确区别。当前 VTK 使用 `OuterEdges` 外边轴、`FURTHEST` 远侧网格、screenSize=14 的文字配置；Graphs 有根据视角翻转网格/标签的逻辑，以及 labelAutoAngle、titleFixed、labelSize、scaleLabelsByCount、labelMargin 等调节口，但没有一组参数能保证复现 CubeAxesActor 的全部排布。Graphs 标签参与 3D 布局，不应把字体大小直接理解为 VTK 的固定屏幕字高。先把旋转时可读、无遮挡、缩放和高 DPI 下大小合适作为验收；若要求与旧图完全一致，可能要增加 QML 文字覆盖层和自有投影/布局，Graphs 的省工优势会减少。不能靠遍历内部私有节点修改布局充当长期方案。[视角与布局源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphsitem.cpp#L2933-L3007)

当前正常 UI 把轴范围两端相等解释为全幅，设备数据本身也都是多行多列。单行/单列不是本轮新增需求；6.11.2 源码已有 lineData 分支，不能沿用旧版本印象断言一律不支持。退化选区是否与 VTK 显示相同仍需单独验证，不从源码分支存在推断实测通过。

## 3. 相机与鼠标

现有 NoRollInteractorStyle 继承 VTK TrackballCamera，常规左键旋转、中键平移、右键拖动缩放，Shift+左键也平移，滚轮缩放。Graphs 默认右键拖动旋转、滚轮缩放；点击还会尝试选择，不是现有按钮规则的直接替代。

| 操作 | Graphs 能提供什么 | 需要本项目处理什么 |
|---|---|---|
| 常规旋转、不随拖动产生任意 roll | 水平/垂直角、环绕与上下限 | 可用 setDragButton 改为左键；速度、方向、越极行为与旧轨迹球不保证相同 |
| 上下方观察 | 默认垂直角 0～90°，提供 min/max 修改口 | 若保留从下方看图，显式放开下限；极点附近行为与文字翻面需验收 |
| 滚轮缩放 | 内置缩放范围、zoomAtTargetEnabled | Graphs 默认会调整目标趋向鼠标所指位置；旧 VTK 的 Dolly 不等于该规则。可以关闭该行为，必要时接管 wheel 匹配手感 |
| 中键/Shift+左键平移 | 可写 cameraTargetPosition | 要补拖动识别及屏幕位移到目标坐标的换算；公开目标每轴限于 [-1,1] |
| 右键拖动缩放 | 可写 cameraZoomLevel | 要补独立拖动手势与缩放曲线，避免同默认旋转争抢事件 |
| 数据更新/改范围后保持视角 | 相机角、缩放、目标是独立属性 | 更新 series/axes 时不要重设 preset 或重新初始化相机 |

平移限制是这轮最大的交互差异：VTK Pan 同时移动相机和焦点，没有当前图表盒内的目标约束；Graphs 的 setter 在源码中明确钳住 target。普通有限平移可用公开接口完成，要求任意距离拖出图表时就不能承诺等价。通过改变数据轴范围模拟平移，会连带改变被裁数据和刻度，含义不同，不算保持现状的解决办法。[默认输入源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/input/qgraphsinputhandler.cpp#L18-L54)、[拖动/滚轮处理](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/input/qgraphsinputhandler.cpp#L214-L327)、[目标限幅源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphsitem.cpp#L7832-L7846)

另记一处现码细节：NoRollInteractorStyle 只覆写 Rotate/Pan 后扶正 view-up，没有覆写 Spin；本机 VTK 9.7 头文件仍列 Ctrl+左键为 Spin。因此“现有所有鼠标组合都绝不翻滚”不是已经证实的事实。无翻滚的既有意图不变，不把这个残余继承入口自动升级成迁移必须保留的功能；本轮不修代码。

## 4. 隐藏与恢复

必须区分三种情况：

1. **StackLayout 切页，图表对象仍常驻**：适合保留现有模式。Graphs 的 `synchData()` 首先检查 isVisible，不可见就返回，CPU 侧 series、轴与相机对象仍在。当前 Spec3DChart 隐藏时只替换最新原始谱并记脏，回来交最新谱与参数一次，这个门控可继续用，不需要攒历史帧。
2. **窗口最小化/不再呈现，或场景图资源被释放**：Qt Quick 可能停止渲染或重建 GPU 资源，这与普通页面 visible=false 不同。数据、范围、色图与相机状态应留在应用/Graphs 的 CPU 对象里，资源重建交给 Quick3D；不能由“普通切页没销毁对象”推断这条恢复链已经稳定。当前可见性门控只针对页面，不应声称最小化时也必然没有应用侧转换开销。
3. **整个 Surface3D/QML 组件销毁重建**：QObject 属性也会丢失，需要控制器保留状态并在创建后恢复；当前 Workbench 全部页面常驻，普通切页不走这条路，不为尚不存在的销毁策略预建另一套缓存。

即使 Graphs 跳过隐藏场景同步，如果应用仍逐帧生成点阵并 resetArray，那些转换已经发生；`handleArrayReset` 在 series 可见时还会调用自动量程扫描，没有用整页可见性挡掉它。故不能删除现有门控并宣称“Qt 自动隐藏，所以全链路零工作”。谱数据/范围门控与主题更新分开：现有色图和 palette 变化可更新保留状态，恢复后应画出最新主题，不应因没有新谱而遗漏。[隐藏同步源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphsitem.cpp#L2609-L2620)、[换数组处理](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphssurface.cpp#L556-L575)、[Qt Quick 资源管理](https://doc.qt.io/qt-6.11/qquickwindow.html#resource-management)

以后若获准运行验证，最小范围是：隐藏期间连续收谱后只显示最后一帧；隐藏时改范围/色图/主题后恢复；旋转/平移/缩放后切页视角不复位；最小化恢复与一次资源重建；跨 DPI/窗口尺寸变化；全部在目标 Direct3D 后端检查，无空白、旧帧覆盖、错误颜色或相机跳变。现有 VTK 的隐藏探针结果不能直接算作 Graphs 已通过。

## 对选型的影响：旧完整功能范围下的判断

若接受 Graphs 自己的坐标布局，以及有边界的相机平移，当前已查到的业务差异可以通过公开接口加应用适配实现；无需自建完整曲面/网格/文字引擎。平顶与局部自动量程本身不构成淘汰理由。

若要求逐项复刻 VTK 的无限平移、轨迹球手感、坐标选边及屏幕文字布局，适配量会明显扩大；用户后续已明确不要求这类复刻，因此这段假设不作为当前待决事项。显示精度、基本曲面与无 Roll 交互、隐藏恢复仍需运行验收。研究未写原型、修改依赖、跑图形测试或批准实施。
