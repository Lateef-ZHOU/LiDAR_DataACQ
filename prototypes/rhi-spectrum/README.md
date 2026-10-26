# QRhi Surface：共享实现与独立演示

2026-10-17：用户已认可独立原型的外观，批准规整接口并接入主程序。主程序与本演示直接编译 `modules/ChartCore/include/UI/Chart/Surface` 的同一套头、QML 画布与 shader，不再维护两份候选。主程序外观也已验收，VTK 旧图及依赖已清除；两套程序都用 D3D11。

## 打开与操作

双击 `run.cmd`，增量构建后打开。`run.cmd -Grid 640x128` 可换尺寸；默认 450×200，参数是距离门×频点。通用演示另支持 160×80、400×80、80×160 等；生产 HOM 配置为 80 门×160 频点。

- 左键拖动旋转；右拖减小方位角，与旧 VTK 方向一致。相机无 Roll，Z 投影竖直。
- 滚轮放大/缩小整幅正交视图，复位回到初始姿态；没有 X/Y 数据域裁剪或轴域缩放。
- Z 两端不同则钳成上下平面；两端相等表示全范围、不钳值。“完整高度”设为 0/0。“平顶示例”设为 30/100。
- 连续数据为独立 DemoSource 的 10 Hz 合成源；默认暂停，可单步。它不在控制器内，也不进入主程序。
- 隐藏页、隐藏窗口或最小化时只保存最新谱；恢复时至多准备一次最新快照，相机保留。

## 接口与责任

公共绘图库位于 `modules/ChartCore/include/UI/Chart`，官邸使用它与 `modules/UICore/qml/Controls` 的基础输入/收缩分区组织业务内容。公共页面、侧栏和日志由 `modules/UICore/qml/Page` 基类装配，`UI/Workbench` 只摆放已有模块，绘图库不引用这些组件。QML 类型名保持；本轮独立模块的资源前缀为 Lidar/UI 与 Lidar/Charts，详见 [模块边界](../../modules/README.md)。

| 文件 | 职责 |
|---|---|
| `modules/ChartCore/include/UI/Chart/Surface/SurfaceChart.qml` | 唯一控制器；原生 var 保存最新 QVector<double>，持 Z 范围/dirty/可见性门控；创建 SurfaceItem，只在数据或范围改变且可见时提交 |
| `SurfaceView.qml` | 主程序的画布与 Z 控件、复位、提示；无颜色图和 X/Y 控件 |
| `SurfaceData.h` | 绘制层纯数值准备：按固定尺寸解释列表、补零、求自动范围或钳值、归一化 |
| `SurfaceItem.h` | 显示入口 setData(values, low, high)，持已准备快照、相机和注记；renderer 同步、上传、绘制与资源恢复 |
| `SurfaceAxes.h` | 根据相机统一选边与绕轴姿态，生成三维 Scene，再投影/避让成 Frame；绘制只消费 Frame |
| `DemoSource.h` / `Main.qml` | 独立程序的合成源和试用界面，不是生产模块的一部分 |

角度图 `append(RxTime, pan, tilt, azimuth, elevation)` 接收原始到料时刻，内部自行转横轴 double 秒；设备 `anglesReady` 与 QML 接线均原样传 RxTime，外部无需知道绘图时间单位。

风羽图 `appendColumn(VerticalWindProfilePtr)` 接收只读整帧：RxTime、起始高度、层间距与按值保存的 `vector<LinAlg::Vec3>`（ENU）。真实反演和虚拟真值共用类型，QML 只转交，图的环形历史保留原帧。高度由均匀网格计算，水平风速用 hypot(u,v)，杆朝向直接从水平分量归一化；静风避免除零，缺测向量不画。垂直速度保留但暂不显示，不参与风羽水平风速。时间转换仅在图内发生。

设备 QML 官邸选择图表地址，从内部 C++ 型号的 `chartParameters()` 取得固定规格，将数据源及完整参数交继承的 `ModulePage` 创建。Workbench 只摆放已有模块页面，不取得后端。C++ 设备不再提供 chartTemplate 或 UI 地址，也不缓存规格；角度图窗口与采样间隔仍来自型号常量。图表只消费创建规格与数据信号。

QML `SurfaceChart` 的 required 属性 rows/columns/maxPower 在创建时传入。设备将 worker 信号转到 GUI 线程，由页面调用 `updateSpectrum(values)`；`setRange(low, high)` 成对更新 Z 范围，`resetCamera()` 无参转给绘图器。原谱经过 QML 原生序列包装，var 只持有与转发，不转 JS 普通数组、不索引或改写；QVector 隐式共享，不套智能指针。

创建接口整理（2026-10-18）：显示版本只由 C++ 快照维护，QML 不保存镜像准备计数；输入接口不再接收诊断帧号。验收工具读取真实显示快照/量程和 GPU 版本，并在工具侧访问坐标排版。生产接口保留渲染同步需要的只读口与实际使用的性能观测口。

绘图器注册为 QML 类型，以 required `configuration` 交入固定行列；组件完成后拒绝重新配置。鼠标旋转和滚轮缩放仍由 C++ 监听。原谱只有 QML 控制器保存，SurfaceItem 只留处理后的 float 高度、显示范围及 GPU 资源；不取回原谱、不留回调。

绘图以行主序读取：行是距离门，列是频点。**短帧补零、空帧全零、超长取前 N 项**；从不沿用旧帧尾部，也不修改原谱。min==max（不论是否零）表示自动范围且不钳；常量正谱范围为 [0,value]，负谱 [value,0]，全零 [0,1]，防止零跨度。含非有限数或跨度不可表示时拒绝本次显示，保留上次画面；控制层仍保存收到的原谱，下一有效帧可恢复。

double 原值在绘制层钳值、归一化后才转成 GPU float。准备只随数据/范围变化发生，鼠标旋转不重复准备/上传高度。CPU 控制状态在 GUI 线程，QRhi 资源只在渲染线程，synchronize 交接不可变快照。窗口恢复时控制层处理“最新数据”，renderer 正常初始化处理“资源恢复”，不混成一个复杂状态机。

## 已定外观

X 为频点下标，Y 为距离门下标，末端都是维度−1；Z 文字是实际数据/钳值范围。世界尺寸保留 2×2×1.4。三轴共用约束朝向和轮廓选边算法：文字平面包含宿主轴，沿轴排列、绕轴尽量面向相机，始终字顶朝轴、字脚朝外；可顺轴或逆轴阅读，不镜像。没有 Z 特殊选边或避让优先级。保留投影压缩，极窄文字按可读性筛选；注记仍为 QQuickPaintedItem 叠加层，不与曲面做深度遮挡。

网格与轴同读 palette.text，固定曲面配色。以较长水平边约十格为目标，按数据点数和世界长度换算至少为一的整数采样步长；零点锚定、视角改变不跳档。网格在曲面 shader 中生成，与高度面共享深度和同次绘制，没有独立线几何。

固定 SSAA：目标宽高各为最终物理像素的 2 倍，Qt 线性缩小；网线导数换回最终像素后计算线宽与过密淡出。不提供运行时 AA 选择。详见[抗锯齿比较](../../docs/maintenance/3d-antialiasing.md)。

## 验证入口与边界

2026-10-18 改为实际 QML 控制器后，450×200 独立自检 **114 项通过**，继续覆盖 3024 种布局、1176 种带 Roll 的测试投影（产品相机仍无 Roll），以及相机操作不重复上传高度、隐藏恢复和资源重建。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-18/chart-layers/rhi/`。本轮其他生产尺寸由在线探针验证，不把上一轮五规格完整自检算成本轮新结果。

`run.cmd -Verify -Grid 450x200` 在真实 Windows 窗口进行像素、输入、布局与生命周期检查；结果默认写构建目录 results，也可指定 -ResultDirectory。需要本机 MSVC/Qt 6.11.2（GuiPrivate、ShaderTools、Test），路径在 run.ps1。升级 Qt 后须重新编译与回归。

本次证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/surface-integration/`。覆盖五个行列组合、短/空/长帧、double 小数与实际大计数范围、三轴统一排版、网格像素、固定 SSAA、连续更新、切页/窗口隐藏/最小化与资源重建。主程序在线链和文件格式检查见[集成探针](../sim-surface/README.md)。

上次集成（2026-10-17）五种行列组合各 114 项、共 570 项通过；每组继续覆盖 3024 种布局和 1176 种带 Roll 的测试投影，产品相机仍无 Roll。原型 /W4 与自身 qmllint 零诊断。

历史外观验收证据分别在 rhi-double-height、rhi-ssaa、rhi-axis-heads；历史性能比较在 aa-comparison。它们描述各自当时版本，不冒充当前完整主程序性能。没有真实硬件谱、长期运行、实际跨屏 DPI 移动或强制设备丢失验证；正常 releaseResources 不是显卡故障测试。

2026-10-18 接口整理回归：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/chart-cleanup-2026-10-18/`。主工程 Release 清理整编 /W4 零警告；69 个单头 /W3 零诊断；qmllint 仅原有 3 条提示；8 秒离屏 stderr 与基线逐字节一致。独立 450×200 原型 114 项、在线探针 78 项全部通过；新增非整倍数时间窗下原生/QML 创建一致性和复位接口范围检查。三轴文字、相机操作不重传、2D 隐藏历史与联动、Surface 隐藏恢复、所有型号页面及 Workbench 生命周期均通过，已查看本次 2D/3D 截图。两个 double 待办及其数据链实现保持不变。未重做硬件联调、长期运行或多屏 DPI 验证。

2026-10-23 角度历史接口：AngleChartItem 同步保存原始 RxTime 与四条曲线，主线程 worldHistory(begin,end) 读取世界角历史；同向回报合并、窗口前值保持，无效/不足历史返回空。创建参数新增可选 historySeconds（缺省等于 windowSeconds）；生产云台历史一小时，显示窗两分钟。GimbalCharts 登记自身到设备的弱引用读口，图表仍由 QML 拥有，设备不保存角度副本。
