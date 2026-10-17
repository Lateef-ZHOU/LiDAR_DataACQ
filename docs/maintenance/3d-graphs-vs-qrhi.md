# Qt Graphs 与 QRhi：实现范围、代码复用和长期维护

2026-10-17。用户要求收窄比较到 Qt Graphs Surface3D 与 QQuickRhiItem/QRhi，先解释成本，不写代码。本页按当前源码与 Qt 6.11 文档核查；没有原型、计时或路线裁定。其他候选、许可出处和逐帧更新源码证据见 [方案总表](3d-rendering-options.md)。

后续已完成 [Graphs 功能与交互逐项核对](3d-graphs-feature-audit.md)：明确平顶、选区内自动高度、零谱量程、刻度扩展、鼠标映射与隐藏恢复的适配边界；公开相机目标限制和内置坐标布局仍需用户接受，不能把本页“可复用/可适配”读作无差异替换。

两条路线都能保留现有页面和业务参数。主要区别是图表内部的责任：Graphs 提供曲面、坐标、文字和相机系统，我们适配业务；QRhi 提供 GPU 接口，QQuickRhiItem 提供 Quick 渲染宿主，我们维护专用谱图。对于当前规则高度面，自建范围可以有限，不必设计通用三维引擎，但完整坐标与交互仍是实质工作。

## QRhi 路线由 Qt 提供什么

默认配置下，QQuickRhiItem 负责把绘制结果作为纹理合成到 Quick 页面，管理输出颜色目标、深度/模板缓冲和 MSAA resolve，并提供 initialize / synchronize / render 生命周期入口。我们使用所在窗口的 QRhi，不另建一套 Direct3D 设备或交换链。Qt 的矩阵、四元数、QML Text / QPainter 字体能力也可继续使用，不需要自造基础数学和字体引擎。

这些设施不替我们创建曲面的图形管线、纹理和着色器，也不自动恢复我们自己的数据、相机和 GPU 对象。尺寸、采样数或窗口改变可能重新调用 initialize；场景图清理可以销毁整个 renderer。Qt 自动管理的目标与我们自建资源要分开处理。synchronize 时 GUI 被阻塞，应保持交接简短。[QQuickRhiItem](https://doc.qt.io/qt-6.11/qquickrhiitem.html#details)、[renderer 生命周期](https://doc.qt.io/qt-6.11/qquickrhiitemrenderer.html)

## 按现有代码拆分复用边界

“保留接口”不等于文件原样不动；“复用算法”不等于当前类可以直接换父类。

| 现有部分 | 可以保留的内容 | QRhi 需要改写或补充的内容 | Graphs 的对应工作 |
|---|---|---|---|
| `Spec3DView.qml`、`ChartHolder`、输入控件 | 布局、四组参数、范围约束、提交/回读、可见性通知大体保留 | 换绘图 item；若用 QML 文字叠加，增加其承载层 | 换成承载 Surface3D 的 item，保留外部控件条 |
| `Spec3DChart` 的 QObject 外观 | Q_PROPERTY、范围检查、通知、日志、颜色下拉、尺寸配置 | 替换 panel 的具体类型与调用，以及 VTK 谱容器；不需要为尚未选定的双后端预建框架 | 同样适配 panel、series/proxy 与数据容器 |
| `setVisibleToUser`、`spec_`、`stale_` | 隐藏时只记最新帧，显示时补推当前参数的策略 | 用新生命周期兑现；没有必要继承 VTK 的 dispatch 命令队列 | 同样控制昂贵数据转换/提交；库不渲染不等于应用不准备数据 |
| `applyClamp`、`rebuildAxes` | 同值代表自动范围、下标裁剪、最小跨度防退化、各轴视觉比例等规则 | 把 VTK 对象操作改为数值变换、shader 参数、范围统计；自动量程仍须有统计来源 | 准备 Graphs 点阵及量程；不能用“设轴 min/max”就假定实现了原来的钳值平顶 |
| `ColorMap.h` | 七张表的名称、顺序、RGB 控制点、256 级线性采样规则 | `vtkColorTransferFunction` / `vtkLookupTable` 改为普通颜色数据与 GPU 色表 | 转为 Graphs gradient/颜色样式，核对高度与色标范围和插值效果 |
| `ChartTicks::decimal` | 十进制阶梯、文字格式、数值位置算法 | 刻度的三维位置、投影、当前外边缘选择、标签避让仍新写；现头通过 AxisText 依赖 2D 基类，适当整理类型依赖即可 | 优先用 Value3DAxis 和公开 formatter；必须保留自有格式时再适配算法 |
| `ChartLabelLayer`、2D `writeSegment` | 几何与文字分层的办法；屏幕空间粗线展开算法可作基础 | 文字层绑着 QuickChartItem 的二维布局，不能直接拿来用；粗线还缺三维投影、近裁剪和深度处理，节点类型也不同 | 标签、网格和轴绘制交给 Graphs，核对外观与遮挡 |
| `NoRollInteractorStyle` | `noRollUp` 的向量计算、世界向上和退化处理规则 | VTK 父类提供的旋转/平移/缩放不能复用；新写输入到相机状态的映射 | 使用公开相机旋转、目标和缩放属性，校准现有手感及允许范围 |
| `syncPalette` | Item 自读 palette、事件驱动更新的约定与取色逻辑 | 颜色交新材质和文字层；新 item 的 palette 连接要重接 | 将应用 palette 映射到 GraphsTheme，验证系统切色；不能假定库主题等于本程序调色板 |

依据：[Spec3DChart](../../include/Chart/Spec3D/Spec3DChart.h)、[Spec3DView](../../include/Chart/Spec3D/Spec3DView.qml)、[ColorMap](../../include/Chart/Spec3D/ColorMap.h)、[ChartTicks](../../include/Chart/Base/ChartTicks.h)、[2D 底座](../../include/Chart/Base/QuickChartItem.h)。`ChartColor` 是可直接调用的纯函数，但它的现有用途是 2D 曲线对比度；把它自动套到连续谱色表会改变谱图配色，不属于纯复用。当前 3D actor 关闭光照，不能为了新底座顺手新增光照/法线效果并算作等价替换。

## QRhi 要新增的六部分

1. **曲面绘制管线。** 为规则网格建立拓扑或按顶点编号生成坐标；准备高度纹理、色表、参数缓冲、shader 和绘制状态。矩阵大小不变时拓扑应能复用。帧更新、改范围、改颜色、拖相机各影响哪些资源，需要明确，避免拖相机也重新上传原始谱。
2. **显示数据与数值变换。** 确定 quint16 / quint64 如何转为显示格式、采样是否精确、先钳值再归一化的次序、零谱与全同值怎么办、裁剪到一行/列怎样显示。R16 是归一化格式，国实大计数不能机械降成 16 位；原始计算/落盘精度与显示精度分开。自动范围需要统计，QRhi 不会凭空替我们求出最大值。
3. **坐标盒、轴、网格与粗线。** 自己选当前外侧轴、后侧网格，生成刻度线，处理曲面与轴的深度关系、共面闪烁、线宽和 DPI。现有 `vtkCubeAxesActor` 承担的这部分功能需要替代；D3D 下 QRhi 不提供硬件宽线，需采用三角形等方法。[QRhi 特性](https://doc.qt.io/qt-6.11/qrhi.html#Feature-enum)
4. **文字布局。** 刻度值计算可以复用，真正新增的是把三维刻度投到屏幕、决定标签显隐与朝向、计算边距并防碰撞。使用 QML Text 或新的 QQuickPaintedItem 可以交给 Qt 排字与栅格化，但覆盖层不会自动与离屏曲面共用深度。若要求文字参与真实三维遮挡，需进一步设计图形层文字方案，成本会上升。这里尚未选实现。
5. **相机与交互。** 维护相机位置、目标、投影、缩放状态，把鼠标动作换成旋转、平移、缩放，处理顶部视角、窗口缩放及无翻滚约束。QMatrix4x4 / QVector3D 等提供数学运算，现有 VTK 交互器并不能脱离 VTK 继续使用。
6. **数据与图形资源生命周期。** GUI 与 renderer 交接只读帧和参数，保证所有权、不读写竞争；明确待显示帧的处理策略。已有隐藏页“只保留最新帧”可以保留，可见时是否舍弃过时帧另需用户确认。renderer 重建时重建 shader/pipeline/纹理并回放最近数据及相机；尺寸、DPI、MSAA 改变也要适配。[renderer 同步与重建](https://doc.qt.io/qt-6.11/qquickrhiitemrenderer.html)

前三项中，规则高度面的绘制本体相对集中；工程判断上，反复调试更容易落在后三项和坐标显示细节。此判断不转换为代码行数或周数承诺。只实现本项目已有谱图功能，不因自建而默认增加拾取、切片、通用场景或多光源。

## Graphs 仍然要做什么

Graphs 提供 Surface3D、三根数值轴、标签/formatter、主题、相机参数、网格、颜色渐变和输入处理；这些都减少我们持有的图形代码。[Surface3D](https://doc.qt.io/qt-6.11/qml-qtgraphs-surface3d.html)、[数值轴](https://doc.qt.io/qt-6.11/qml-qtgraphs-value3daxis.html)、[formatter](https://doc.qt.io/qt-6.11/qvalue3daxisformatter.html)、[series 颜色](https://doc.qt.io/qt-6.11/qml-qtgraphs-abstract3dseries.html)

应用仍需完成四类适配：

- **数据点阵与参数。** 把行主序谱组织成 proxy 点阵，处理尺寸与所有权；Graphs 高度在 Y 轴，现有 VTK 高度在 Z 轴，需要内部坐标映射，保持用户看到的“频率、距离门、功率”含义。QVector3D 使用 float，大计数同样要评估显示精度，必要时显示坐标归一化并通过 formatter 表达原值；不能降低算法输入或文件精度。钳值、自动量程、范围两端相等的业务语义仍由应用明确兑现。
- **颜色和主题。** 接现有下拉与 RGB 控制点，匹配按功率范围着色的口径；映射应用调色板，确认光照和默认着色不会改变现有读数观感。
- **相机和页面状态。** 接现有交互要求、隐藏页更新与重建恢复。公开 cameraTargetPosition 被限定在归一化轴范围内，因此不能假定和 VTK 平移完全一样；如果现有手感必须逐点一致，应先核对公开接口能力，不能直接承诺。[相机参数](https://doc.qt.io/qt-6.11/qml-qtgraphs-surface3d.html#cameraTargetPosition-prop)
- **运行时验证与性能定位。** 固定/自动量程、字体、DPI、深浅色、裁剪与隐藏恢复都要实测。已有内部派生与整面纹理成本是真实限制，但当前 90,000 点还没有性能不达标的证据；不应为尚未测出的瓶颈修改 Qt 私有实现。

Graphs 成本最低的前提是接受公开 API 能实现的外观和交互。若必须完全复刻 VTK 的轴选择、标签布局或无边界相机行为，且公开扩展口不够，优势会收窄。维护 Graphs 源码分叉会让我们同时承担图表库与 Qt 升级的维护，不作为默认方案。

## 两条路线都要算入的迁移成本

**替换渲染器与彻底移除 VTK 依赖是两个范围。** 当前 worker、信号、径向风算法和落盘都使用 `vtkSmartPointer<vtkUnsignedLongLongArray>`。只替换图表可以暂接这个容器，但仍会保留 VTK CommonCore 等依赖；彻底移除需要统一换数据载体、队列元类型与读口，保持跨线程不可变份额的生命周期。算法的计算公式可以保留，不等于签名和适配完全不用改。

尤其不能因为国耀原始数据是 quint16 就顺手把当前 Rawspec 文件改成 16 位：`AcqSaver::doSaveSpec` 明确按 quint64 写出，国实也有大计数。这是文件兼容性，不是渲染优化。依据：[RadialWind::Calc](../../include/Algorithm/Wind/RadialWind.h)、[AcqSaver](../../include/Device/DAQ/AcqSaver.h)、[各卡 worker](../../include/Device/DAQ/)。两条路线都应保留原始数值与既有落盘口径，仅转换显示所需的数据。

当前入口 `QQuickVTKItem::setGraphicsApi()` 强制配合 OpenGL，切 D3D 要调整应用启动及依赖/打包。QQuickRhiItem 使用窗口同一后端，不能在同一个 Quick 窗口里把旧 VTK 留在 OpenGL、仅让新 item 使用 D3D。正式换后端后，还要复验现有 2D 自绘、字体、主题和页面切换；这也是两案共同成本。[启动入口](../../src/main.cpp)、[同窗口后端约束](https://doc.qt.io/qt-6.11/qquickrhiitem.html#details)

## 长期维护：成本由谁承担

| 变化或故障 | Qt Graphs | QQuickRhiItem/QRhi |
|---|---|---|
| 增加同形谱图、调整颜色或范围 | 主要复用适配层，使用现成属性 | 已有专用图表也能复用；不是每台设备重写 renderer |
| 标签挤压、轴位置、输入手感问题 | 先查公开配置/formatter；无法表达时受库边界限制 | 可以直接修，但布局/投影/输入代码和测试长期归我们 |
| Qt 补丁/次版本升级 | 主要走公开 Graphs API，需复验行为和性能回归；不保证零改动 | 除回归外还可能修 QRhi、shader/pipeline 接口；QRhi 不保证源码/二进制兼容，不表示每次升级必坏 |
| 显卡、DPI、MSAA、窗口生命周期问题 | Qt 承担大部分底层实现；应用仍须复现、验证并必要时等修复或固定版本 | Qt 承担驱动后端，我们还需排查自有资源绑定、线/文字、深度与重建逻辑 |
| 大数据或高刷新率优化 | 改数据准备和公开设置；内部转换/上传方式控制有限 | 可区分数据、相机、范围、色表更新，自定格式和上传；效果仍要测 |
| 新维护者接手 | 主要读业务适配与 Graphs API | 还要理解着色器、坐标变换、线程交接和GPU资源寿命；需要更完整的设计说明 |
| 许可与发布 | 持续管理 GPLv3 或商业许可条件及依赖 | Qt LGPLv3 等条件及依赖；少了 Graphs 的许可限制，不等于无许可工作 |

QRhi 的兼容性边界见[官方契约](https://doc.qt.io/qt-6.11/qrhi.html#details)。可以把 QRhi 类型限制在渲染实现内部、固定一个已验证 Qt 版本、仅验证实际支持的 Windows/D3D 后端，控制影响范围；这些方法不会消除自建图表的责任，也没有要求本项目同时支持所有 QRhi 后端。

## 当前判断与待决定点

若 Graphs 的公开接口能满足已定交互与视觉要求，且许可可接受，它在初次交付和日后维护上更省。QRhi 的价值是 LGPL 选择、精确掌控视觉行为与数据通路；代价是把原来由 VTK/Graphs 维护的图表规则接到本项目中。现有 2D 自绘经验和纯算法能降低起步成本，但不能把完整 3D 图表的成本降成“只写一个曲面 shader”。

下一步若继续讨论，应明确：是否接受 Graphs 的合理交互差异；哪些视觉行为必须等价；是否将完整去 VTK 纳入同一轮；以及刷新率、延迟和精度的验收值。这些均未在本页擅自裁定。本轮只分析并记录，不写代码或原型，不承诺实测性能和工期。
