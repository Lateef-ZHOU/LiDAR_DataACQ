# 3D 功率谱替代 VTK：按许可与成图成本收窄候选

**历史研究（2026-10-18 标明范围）**：后续已采用 QRhi、移除 VTK 并统一 Direct3D11。下面的候选、许可和成本是 10-17 研究快照；正文中的“当前”指研究阶段，不表示仍在选型。现行接口及验证见[共享绘图库](../../prototypes/rhi-spectrum/README.md)，许可信息再次用于交付前仍须按具体版本核实。

核查日期：2026-10-17；环境：Windows / MSVC / Qt 6.11.2。Qt 内部实现以官方 `v6.11.2` 源码为准，第三方状态是当次检索快照。该研究阶段只查资料与源码，尚未安装新依赖、编写原型或测性能。

用户随后要求重点比较 Graphs 与 QRhi；当时拆出的可复用部分、自建范围、去 VTK 的共同工作与长期维护责任，见[两案实现与维护成本](3d-graphs-vs-qrhi.md)。

**最新范围（2026-10-17 用户定）**：只强制基本高度面、Z 钳值范围、无 Roll 旋转与缩放；可固定一种配色，不复刻 VTK 外观。本文的候选、许可和更新通路证据继续有效；完整坐标/标签/平移的成本只能作为可选增量，当前两案的成本判断以[最小需求比较](3d-graphs-vs-qrhi.md)为准。

**补充调查后，主比较保留 Qt Graphs Surface3D 与 QQuickRhiItem/QRhi：前者减少完整图表的开发，后者更符合 LGPL 偏好并允许控制数据通路。** Qt 3D 确有 LGPL 与 D3D11 的 Qt Quick 接入路径，但弃用状态和自建图表成本使它降为备选。第三方也并非没有 Qt Quick 图表：ChartDirector 提供 QmlChartViewer 和曲面图，不过公开路线是生成图像后显示，未确认原生 D3D 曲面后端。本次没有找到同时满足宽松许可、成熟科学曲面、原生 Qt 6 Quick 和已确认 D3D 的第三方成品；这不是整个生态不存在的证明。最终取舍应由许可与实现成本的权重决定，不能以未经实测的性能猜测代替。

## 现有功能基线与实际规模

研究所用数据尺寸是 **450×200、640×128、80×160、400×80**，最大一帧 90,000 点；没有已定的 4096² 需求。当时的 VTK 路径包含加宽、钳值、复制和几何构造，不能用“零拷贝”作基准。旧实现还带有行列裁剪、自动量程、可切换颜色、坐标盒/外边轴/后侧网格、平移等能力；它们仅是历史实现参考，不是全部必须保留的需求。窗口和隐藏恢复仍须正确。旧实现可查 Git `8fe18e7` 的 `include/UI/Chart/Spec3D/Spec3DChart.h`（当前文件已删除）。当时没有查明 VTK 线条根因，也没有将更换图形 API 视为几何、深度或抗锯齿的自动修复。

以下成本是根据缺失功能和接入层数作出的**工程判断**，不是实测速度、代码行数或工期。两条主路线已按最新最小需求更新；其他候选保留前轮完整图表范围的估算，本轮没有重开选型。许可列描述组件声明；采用时仍须锁定版本、发布方式及完整依赖清单。

| 候选与位置 | 许可 | Direct3D 与 Qt Quick 接入 | 实时更新通路 | 实现成本与范围 |
|---|---|---|---|---|
| **Graphs Surface3D：主比较** | 商业或 GPLv3 | 原生 Quick 图表，经 Quick 3D 支持 D3D11/12 | 点阵转 QVector3D；脏更新重做当前显示区域的派生数据与高度纹理 | **较低**；曲面、相机与轴已有，接钳值数据，不再复刻 VTK 细节 |
| **QQuickRhiItem + QRhi：主比较** | Quick/Gui 有 LGPLv3 选项 | 原生 Quick Item；与窗口共用 D3D11/12 RHI | 可控制高度格式、上传范围与缓冲寿命，仍有传递/同步成本 | **最小需求下中等**；专用曲面、简单相机、同步和重建；完整图表是额外范围 |
| Quick 3D 自建：条件保留 | 商业或 GPLv3 | 原生 Quick 3D 场景，D3D11/12 | 静态网格＋高度纹理；TextureData 整块复制/上传 | 中至高；省场景底座，仍自建轴、刻度与交互规则 |
| Qt 3D：条件保留 | LGPLv3 可选 | Scene3D 有 RHI/D3D11 路径；D3D12 未确认 | 可局部更新；有前后端同步与阻塞帧处理 | 高；无完整图表；自 6.8 弃用 |
| ChartDirector：商业成图备选 | 商业专有 | QmlChartViewer 显示生成图像；未确认原生 D3D | 重绘成图、图像传递与显示；内部成本未知 | 图表本体低；需接受图像路线并验证刷新/交互 |
| bgfx / Diligent：底层备选 | BSD-2-Clause / Apache-2.0 | 引擎支持 D3D11/12；未确认现成 Qt 6 Quick 组件 | 动态缓冲、区域纹理更新；自行接入 Qt 时序 | 很高；图表之外还要维护引擎与 Quick 互操作 |
| Ogre：低优先级底层备选 | MIT | 已确认 D3D11；官方 Qt 接入以 QWindow 为核心 | 本轮未完整追踪动态曲面上传 | 很高；仍需 Quick 接入与科学图表 |
| Plotly.js + WebEngine：网页备选 | Plotly MIT；宿主与 Chromium 依赖另核 | QML WebEngineView；WebGL 可经 ANGLE 到 D3D11 | C++→网页→图表→WebGL；默认 WebChannel 有 JSON/异步边界 | 图表本体低；增加浏览器、传输与部署成本 |
| SciChart / LightningChart：商业备选 | 商业专有，按 .NET/JS 产品核实 | .NET 有 DirectX 但不是 Quick 控件；JS 是 WebGL | 有实时高度场接口；跨宿主传输仍须设计 | 图表本体低；托管宿主或网页桥接成本明显 |

Graphs 经 Quick 3D 使用 RHI，Quick 3D 与 QQuickRhiItem 均支持 D3D11/12；QQuickRhiItem 使用所在窗口的同一后端，不能让同窗一个 Item 走 D3D、另一个仍走 OpenGL。([Quick 3D 后端](https://doc.qt.io/qt-6.11/qtquick3d-requirements.html)、[QQuickRhiItem](https://doc.qt.io/qt-6.11/qquickrhiitem.html#details))

Graphs 与 Quick 3D 是 GPLv3/商业许可，不能套用基础 Qt Quick 的 LGPL。QQuickRhiItem 是公开类，QRhi 则不保证源码/二进制兼容，需链接 `GuiPrivate`；**Private 不等于 GPL-only**。Shader Tools 也要分开看：6.11.2 的 QShaderBaker 库有 LGPLv3 选项，构建工具 qsb 为 GPLv3 加 Qt 例外或商业许可，不能仅凭构建时用 qsb 就断言应用必须 GPL。([Graphs](https://doc.qt.io/qt-6.11/qtgraphs-index.html#licenses-and-attributions)、[Quick 3D](https://doc.qt.io/qt-6.11/qtquick3d-index.html#licenses-and-attributions)、[QQuickRhiItem 许可](https://github.com/qt/qtdeclarative/blob/v6.11.2/src/quick/items/qquickrhiitem.h#L1-L3)、[QRhi 契约](https://doc.qt.io/qt-6.11/qrhi.html#details)、[Baker](https://github.com/qt/qtshadertools/blob/v6.11.2/src/shadertools/qshaderbaker.h#L1-L3)、[qsb](https://github.com/qt/qtshadertools/blob/v6.11.2/tools/qsb/qsb.cpp#L1-L3))

## Qt 3D 有真实 D3D11 接入，第三方没有消除集成代价

**Qt 3D 的更正是“可走 D3D11，但不宜作为新开发的默认答案”。** Scene3D RHI 复用 Quick 窗口的 QRhi，创建独立颜色/深度目标后纹理合成；只支持名为 FBO 的模式，Underlay 有断言限制，FBO 在此不表示只能 OpenGL。6.11.2 有 D3D11 创建与 HLSL 生成分支，相关判断未覆盖 D3D12，不能从 QRhi 的能力外推 Qt 3D 已支持 D3D12。官方自 6.8 起不建议新代码采用 Qt 3D，同时明确 KDAB 仍维护严重错误和安全修复，不能写成无人维护。([RHI 合成](https://github.com/qt/qt3d/blob/v6.11.2/src/quick3d/quick3dscene3d/scene3drenderer.cpp#L391-L504)、[shader 分支](https://github.com/qt/qt3d/blob/v6.11.2/src/plugins/renderers/rhi/graphicshelpers/submissioncontext.cpp#L1440-L1470)、[许可](https://doc.qt.io/qt-6.11/qt3d-index.html#licenses-and-attributions)、[维护政策](https://doc.qt.io/qt-6.8/whatsnew68.html#qt-3d-module))

日后验证须显式指定 `QT3D_RENDERER=rhi` 并检查 Quick 实际为 D3D11：文档对默认后端有矛盾，6.11.2 加载器无环境变量时选择 OpenGL。Qt 3D 有相机和文字积木，没有科学坐标轴系统；多线程 jobs 也不等于 GUI 无等待，Scene3D 在主线程调用的 `processFrame()` 明确阻塞。([默认选择](https://github.com/qt/qt3d/blob/v6.11.2/src/render/frontend/qrenderaspect.cpp#L899-L910)、[帧处理](https://github.com/qt/qt3d/blob/v6.11.2/src/quick3d/quick3dscene3d/scene3ditem.cpp#L447-L478))

**ChartDirector** 是本次补到的成品例外：确有 Qt Quick 控件与包含轴、色标、视角的 SurfaceChart，旋转示例通过改变视角重生成图像。它可在接受商业许可与图像交付时保留；没有内部源码证据，不能进一步断言全部计算都在 CPU。下载页为 C++ 7.2，部分 API 文档仍标 7.1，采用前须对齐版本。([QML 控件](https://www.advsofteng.com/doc/cdcppdoc/QmlChartViewer.htm)、[交互曲面](https://download.advsofteng.com/tutorials/interactive_surface_chart/interactive_surface_chart.html)、[许可](https://www.advsofteng.com/doc/cdcppdoc/license.htm)、[下载](https://www.advsofteng.com/download.html))

bgfx、Diligent、Ogre 是仍在更新的宽松许可渲染底座。Diligent 可附着现有 D3D11 device/context，但没有替项目处理 Quick 的线程、合成、纹理寿命和重建。对一张规则高度面，尚无证据显示增加一个引擎比 Qt 自带 QRhi 更省完整图表开发。([bgfx 能力](https://bkaradzic.github.io/bgfx/overview.html)、[bgfx 许可](https://github.com/bkaradzic/bgfx)、[Diligent](https://github.com/DiligentGraphics/DiligentEngine)、[附着接口](https://github.com/DiligentGraphics/DiligentCore/blob/master/Graphics/GraphicsEngineD3D11/interface/EngineFactoryD3D11.h)、[Ogre](https://github.com/OGRECave/ogre)、[其 Qt 接入](https://github.com/OGRECave/ogre/blob/master/Components/Bites/src/OgreApplicationContextQt.cpp))

Plotly.js 能减少图表本体工作，却增加 WebEngine 进程、C++→网页数据传输和网页内更新；ANGLE 支持 D3D11，不保证具体 WebEngine 实例一定使用它。SciChart/LightningChart 的 .NET 产品有 DirectX 图表，JS 产品有 WebGL 高度场：前者引入托管宿主，后者保留网页边界，都不是当前已确认的原生 Qt Quick C++ 曲面控件。([Plotly 许可](https://github.com/plotly/plotly.js)、[更新 API](https://plotly.com/javascript/plotlyjs-function-reference/)、[WebEngine 架构](https://doc.qt.io/qt-6.11/qtwebengine-overview.html)、[WebChannel](https://doc.qt.io/qt-6.11/qtwebchannel-javascript.html)、[ANGLE](https://chromium.googlesource.com/angle/angle/+/main/README.md)、[SciChart 产品](https://www.scichart.com/frequently-asked-questions/getting-started/)、[LightningChart View3D](https://lightningchart.com/net-charts/docs/beginners%20guide/View3D-series/3d_chart/))

退出本轮 D3D＋Quick 主名单的有：**QwtPlot3D**（zlib 式许可，所查 Qt 6 分支仍依赖 OpenGLWidgets/GLU）、**QPlot3D**（LGPL-3.0 的 OpenGL 曲线 Widget，未确认所需曲面/Quick 能力）、**QtQuickPlotScene**（MIT，现有功能证据为二维），以及 **Qt Data Visualization**（商业/GPLv3、OpenGL，自 6.10 弃用）。([QwtPlot3D 构建](https://github.com/SciDAVis/qwtplot3d/blob/b2655743d30ed3185f3c0e2626b33a1d29655216/CMakeLists.txt)、[其许可](https://github.com/SciDAVis/qwtplot3d/blob/b2655743d30ed3185f3c0e2626b33a1d29655216/LICENSE)、[QPlot3D](https://github.com/pstrom77/QPlot3D)、[QtQuickPlotScene](https://github.com/pwuertz/QtQuickPlotScene)、[Data Visualization](https://doc.qt.io/qt-6.11/qtdatavisualization-index.html))

## 更新开销已经能定位，快慢仍需按真实帧率验证

**Graphs 的行更新入口不承诺只更新一行 GPU 纹理。** 6.11.2 数据变脏后，`updateModel` 遍历当前 `sampleSpace`，归一化并重建高度数组和 CPU `SurfaceVertex`，再复制成 RGBA32F 字节。只改一行也走这段整面派生，但“整面”是显示区域，不必等于原始完整矩阵。GPU 顶点/索引设置另受 `m_isIndexDirty` 控制，不能说每帧必重建全部 GPU 几何。自动量程扫描也有条件：三轴固定可避开。每边 4096 的常量确实存在，但只属于此版本 Surface 实现，当前尺寸远未触及。([派生与限制](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphssurface.cpp#L1536-L1716)、[几何分支](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphssurface.cpp#L1718-L1768)、[量程入口](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphssurface.cpp#L438-L467))

外层数组共享、双缓冲只能改善交接与写时分离，不能取消内部派生。Graphs 的 `beforeSynchronizing` 连接未指定 DirectConnection，不能凭函数名把转换全算到渲染线程；目标应用还要分段测 GUI 工作、同步等待和提交。**现有证据不足以认定 90,000 点使 Graphs 不可用。** ([连接源码](https://github.com/qt/qtgraphs/blob/v6.11.2/src/graphs3d/qml/qquickgraphsitem.cpp#L6758-L6786)、[连接线程规则](https://doc.qt.io/qt-6.11/qt.html#ConnectionType-enum))

Quick 3D 自定义高度纹理能去掉 Graphs 的通用图表派生，却不是零拷贝：TextureData 外层共享 QByteArray 后，BufferManager 仍复制整块字节并提交整幅纹理；同尺寸 GPU 纹理可复用，公开入口没有区域更新参数。Qt 3D 有缓冲/纹理局部更新，但维护前后端 CPU 状态和更新队列，也不能固定宣称每帧只复制一次。([Quick 3D 复制/上传](https://github.com/qt/qtquick3d/blob/v6.11.2/src/runtimerender/resourcemanager/qssgrenderbuffermanager.cpp#L1134-L1170)、[Qt 3D 缓冲同步](https://github.com/qt/qt3d/blob/v6.11.2/src/render/geometry/buffer.cpp#L61-L110)、[纹理更新](https://github.com/qt/qt3d/blob/v6.11.2/src/render/texture/qabstracttexture.cpp#L1082-L1088))

QRhi 可控制格式与局部上传，仍有 CPU/GPU 传递：指针版描述复制字节，QByteArray 版共享也不保证后端没有 staging。`synchronize()` 运行时 GUI 被阻塞，应只作短交接。R16 是 **UNORM**，不是整数 shader load；R16F 不能精确保留全部 16 位整数。若保留现有 quint64 显示口，仍须转换、归一化或拆通道；普通 float 也不能精确保留全部 64 位整数，原始算法/落盘精度应另行保留。([上传契约](https://doc.qt.io/qt-6.11/qrhitexturesubresourceuploaddescription.html#details)、[同步](https://doc.qt.io/qt-6.11/qquickrhiitemrenderer.html#synchronize)、[格式](https://doc.qt.io/qt-6.11/qrhitexture.html#Format-enum)、[D3D11 映射](https://github.com/qt/qtbase/blob/v6.11.2/src/gui/rhi/qrhid3d11.cpp#L1662-L1695))

格式乘法给出量级：90,000 点的 R16 为 **180,000 字节**、R32F 为 **360,000 字节**、Graphs RGBA32F 高度为 **1,440,000 字节**。这不含点阵、几何、颜色、上传缓存，不是总内存或耗时。本项目当前整谱到达，局部更新 API 也不能减少全部变化的数据；应测“处理链产生帧→图表可见”，不能只测 setter 返回时间。

## 自建工作：资源生命周期必需，复杂图表规则已改为可选

Graphs 已有三轴、标签、主题、相机、网格、曲面/wireframe 和 MSAA，因此成图成本低；当前要验证钳值形成平顶而非剔除、无 Roll 与缩放、状态恢复，不再把外边缘轴列为验收条件。Quick 3D、Qt 3D 的相机/文字对象只能减少底层工作；若另做详细刻度、标签朝向、遮挡与碰撞规则，仍由项目承担，但这些已不是最小方案必需项。([Surface3D](https://doc.qt.io/qt-6.11/qml-qtgraphs-surface3d.html)、[Quick 3D 相机](https://doc.qt.io/qt-6.11/qml-qtquick3d-helpers-orbitcameracontroller.html)、[Qt 3D 文字](https://doc.qt.io/qt-6.11/qt3dextras-qtext2dentity.html))

QQuickRhiItem 已管理颜色目标、默认深度/模板与 MSAA resolve，不必从零写这些设施；专用曲面管线、简单相机和数据恢复须自建。坐标盒/刻度现在是可选增量：若需要粗轴，D3D11/12 QRhi 不支持硬件宽线，须展开三角形等；若需要叠加 QML Text，要明确其不与曲面共用深度。尺寸改变与资源失效重建是必需的生命周期工作，不因外观简化而消失。([自动目标](https://doc.qt.io/qt-6.11/qquickrhiitemrenderer.html#initialize)、[MSAA](https://doc.qt.io/qt-6.11/qquickrhiitem.html#sampleCount-prop)、[WideLines](https://doc.qt.io/qt-6.11/qrhi.html#Feature-enum))

其他接入没有消除这些工作：QSGRenderNode 共用主 pass，官方定位偏 2D/2.5D，真 3D 深度写入与 Quick 堆叠受约束；自定义 QSG 材质也不是独立 3D 引擎。QQuickFramebufferObject 仅支持 OpenGL。原生 D3D11/12 离屏纹理可以交给 Quick，但增加设备/同步管理，NativeInterface 也不保证跨版本兼容。因此暂不优先于 QQuickRhiItem，这是接口职责判断，不是速度结论。([接入比较](https://doc.qt.io/qt-6.11/qtquick-scenegraph-customrendernode-example.html)、[QQuickFramebufferObject](https://doc.qt.io/qt-6.11/qquickframebufferobject.html#details)、[原生纹理](https://doc.qt.io/qt-6.11/qnativeinterface-qsgd3d11texture.html#fromNative)、[兼容边界](https://doc.qt.io/qt-6.11/native-interfaces.html#source-and-binary-compatibility))

## 当时的建议与后续结果

**若 LGPL/宽松许可仍是首要条件，优先评估 QQuickRhiItem/QRhi 的完整实现范围；若接受 GPLv3 或商业许可并优先减少维护，先把 Graphs 作为成图基线。** Quick 3D 应在明确 Graphs 某项功能或数据通路不足后提升优先级，否则同样承担 GPL/商业许可却额外自建图表。Qt 3D 暂无足以抵偿弃用及同步复杂度的优势证据。第三方则须先接受商业图像、浏览器、托管宿主或额外引擎条件。这是推荐顺序，不是用户裁定。

后续 QRhi 原型已完成高度面、钳值、相机、隐藏/正常资源重建及外观验收，并接入主程序，VTK 随后移除。结果见[共享绘图库](../../prototypes/rhi-spectrum/README.md)和[在线验证](../../prototypes/sim-surface/README.md)。这些验证未提供候选间同条件性能排名；演示更新频率不等于性能上限。
