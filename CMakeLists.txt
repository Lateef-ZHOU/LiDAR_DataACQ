cmake_minimum_required(VERSION 3.16)
project(LiDAR_DataACQ VERSION 7.0 LANGUAGES CXX)

# 禁止内部构建，必须使用外部构建
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
            "内部构建(in-source build)不被允许。请使用外部构建(out-of-source build):\n"
            "  mkdir build && cd build && cmake ..\n"
            "  或删除当前构建目录: rm -rf CMakeFiles/ CMakeCache.txt"
    )
endif ()

set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release")

# 依赖搜索路径 —— Qt 后缀按编译器自动选择
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(QT_COMPILER_SUFFIX "msvc2022_64")
    add_compile_options("/utf-8")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    if(CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
        set(QT_COMPILER_SUFFIX "msvc2022_64")
    else()
        set(QT_COMPILER_SUFFIX "llvm-mingw_64")
    endif()
    add_compile_options("-finput-charset=UTF-8")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(QT_COMPILER_SUFFIX "mingw_64")
    add_compile_options("-finput-charset=UTF-8")
else()
    message(FATAL_ERROR "不支持的编译器: ${CMAKE_CXX_COMPILER_ID}")
endif()

set(CMAKE_PREFIX_PATH
        "C:/CPPLibrary/Qt/6.11.2/${QT_COMPILER_SUFFIX}"
        "C:/CPPLibrary/NPCap"
        "C:/CPPLibrary/VTK"
        "C:/CPPLibrary/libserialport"
)

# 寻找依赖
find_package(Qt6 REQUIRED COMPONENTS
        Gui
        Qml
        Quick
        QuickControls2
        # QtQuick.Dialogs（PathField 的选文件夹 / 选文件对话框）——只为拖上它那个 QML 插件
        QuickDialogs2
)

# libserialport（同步阻塞串口 I/O，不用 Qt6::SerialPort；安装自带 CMake 包，imported target 携带头 / 库 / 配置映射）
find_package(libserialport REQUIRED)
find_package(NPCap REQUIRED)
set(VTK_COMPONENTS
        CommonCore
        CommonDataModel
        FiltersGeometry
        RenderingCore
        RenderingOpenGL2
        RenderingAnnotation
        GUISupportQt
        GUISupportQtQuick   # QQuickVTKItem：3D 面板是 QQuickItem
        InteractionStyle
)
find_package(VTK REQUIRED COMPONENTS ${VTK_COMPONENTS})

# ============================================================
# 头文件
# ============================================================
set(INCLUDE_FILES
        # ── Device 栈 ─────────────────────────────────────────────────────────
        # **一层一夹，夹即继承树**（用户定，2026-10-03；推翻此前"设备族不占目录层、按活跃度分"的旧裁决）：
        #   Base/（机制与契约）← Handle/（两条连接机制）← GMB/ DAQ/（族层）← 族夹里的型号夹 ← DeviceHub.h。
        #   包含方向只往上不往下：Base 不认识 Handle，族层不认识型号，连接层不认识设备层。
        #   连接方式仍不是分型号的依据——它只是 Device<> 的一个模板实参，GMB/Mczt 这台云台与两张采集卡共用 pcap。
        # Base/ 机制四件（分层：连接契约 → 运行契约 → 设备实现 → 协程编排）+ 三个叶子词：
        ${CMAKE_SOURCE_DIR}/include/Device/Base/HandleBase.h    # Handle<ParamT,ConnT>（conn 四口 + RX/TX 两裁决）+ RXRuling/TXRuling + DataCallback
        ${CMAKE_SOURCE_DIR}/include/Device/Base/SoleOwner.h     # 独持强份额、只交弱观测（等待器的组合与账本共用）
        ${CMAKE_SOURCE_DIR}/include/Device/Base/RunBase.h       # 运行层契约：Collector 基类 + CollectorLike 钉扣 + DoneFn / DeviceLock / NoWatchdogMs
        ${CMAKE_SOURCE_DIR}/include/Device/Base/DeviceBase.h    # DeviceBase 锁层 + Device<HandleT,CollectorT>（run 状态单槽 State + 看门狗 + start）
        ${CMAKE_SOURCE_DIR}/include/Device/Base/DeviceCoro.h    # 协程调用面（DeviceCoro + RunAwaiter + SleepAwaiter + HeldLock）
        # Handle/ 两套连接机制（协议词汇 + Handle 各一对）：协议政策（成帧/信封/甄别/组包）归各自 Handle；
        # UI 组合框要的 Info 结构 + 枚举函数随协议文件走，不拖进设备依赖。
        ${CMAKE_SOURCE_DIR}/include/Device/Base/RxTime.h         # 到料时刻一个词（纯 chrono 别名）：Handle 交出 / Collector 收下，两层共用的叶子
        ${CMAKE_SOURCE_DIR}/include/Device/Base/DeviceLog.h      # 本台设备日志（50 条环形数组；post 跨线程安全，含 Q_OBJECT）
        ${CMAKE_SOURCE_DIR}/include/Device/Handle/SerialProtocol.h # PelcoFrame（Pelco-D 帧 + kindOf 甄别）+ SerialPortInfo + availablePorts
        ${CMAKE_SOURCE_DIR}/include/Device/Handle/SerialHandle.h   # 串口连接机制：SerialParams + SerialHandle（四原语 + onRX 成帧 + onTX 信封）
        ${CMAKE_SOURCE_DIR}/include/Device/Handle/PcapProtocol.h   # 网络协议词汇底座（值对象 + 帧族 + Filter 谓词 + kindOf）+ NetworkInterfaceInfo
        ${CMAKE_SOURCE_DIR}/include/Device/Handle/PcapHandle.h     # 网络连接机制：PcapParams + PcapHandle（四原语 + onRX 甄别 + onTX 组包 + ARP 学习）
        # GMB/ DAQ/ 设备族两层（各一文件：非模板族基供编排层擦除 + 模板族层写一次族级样板）——
        # 族基**旁挂**在设备链之外（Device<H,C> : DeviceBase，族层多重继承二者），见 GMBDevice.h 头注。
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceHub.h    # 装配根：值持有全部具体官邸，出借给工作台
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/DAQWorker.h # 采集卡族的帧处理契约，兼队列投递的锚点
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/DAQCollector.h  # 采集卡族收集器基：族标签 + 字节缓冲（另有 RxTime → QDateTime 的桥）
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/GMBCollector.h  # 云台族收集器（族级具体类）：到位 + 驻留判据，measured() / target()
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/GMBDevice.h  # 云台族：GMBDeviceBase（造斗 / 世界 ⇄ 云台换算 / 安装标定）+ GMBDevice<H>（可变点 makeMoveCollector / decodeStream）
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/DAQDevice.h  # 采集卡族：DAQDeviceBase（acquire / prepare / consume）+ DAQDevice<H,C>（可变点 makeAcqCollector）
        # 采集卡族的共同语言（住族层，不进任一型号夹：两张卡都用它）
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/AcqSaver.h              # 落盘：功率谱 / 径向风 / 风廓线 + 三个路径格式化口
        # ── 型号夹，住各自族夹之下（宪法 / 运行侧[常量 + 意图或收集器] / 官邸 + 自己的 .qml 脸；采集卡另有 worker）──
        # GMB/Sqaf：Pelco-D 串口云台。中间 4 字节的高层协议（词汇 / 角↔码 / 应答语义）随官邸走。
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/Sqaf/SqafConfig.h        # 型号夹宪法（常量店独立成文件——夹内皆可读）
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/Sqaf/SqafRunSide.h       # 运行侧：SqafVocab 收发词汇典 + SqafMoveMeta + 意图 → 指令
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/Sqaf/SqafDevice.h        # 官邸（造斗 + 解应答 + 设备页直发）
        # DAQ/Hfnl：国实卡。一次 run 收满一张谱（累积时长随 acquire 下单，眼下只用来算看门狗时限）。
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/Hfnl/HfnlRunSide.h       # 运行侧：常量店 + HfnlCollector（命令 / 时限 / 攒料判齐 / 造下一只）
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/Hfnl/HfnlDevice.h        # 官邸（六张图 + worker 接线 + 测试采集）
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/Hfnl/HfnlWorker.h        # [工作线程] 帧处理：抽谱 + 径向风 + 风廓线环，算完发信号（随卡走）
        # DAQ/LidarQ：国耀卡。常发流——无启动命令，靠帧号 + 包序重组整帧，故**不设看门狗**。
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/LidarQ/LidarQRunSide.h   # 运行侧：协议常量 + LidarQGeometry（两规格预设）+ LidarQCollector
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/LidarQ/LidarQDevice.h    # 官邸（三张图 + worker 接线 + 累积时间直发口 + 测试采集）
        ${CMAKE_SOURCE_DIR}/include/Device/DAQ/LidarQ/LidarQWorker.h    # [工作线程] 帧处理：抽谱（quint16 加宽，不 swap）+ 径向风（物理常量占位待实测）
        # GMB/Mczt：走 pcap/UDP 的**云台**——正因为它，采集词汇不能挂连接层（见 PcapHandle.h 尾注）。
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/Mczt/McztVocab.h         # 协议实现层：EB90/146F 帧常量 + AxisCmd 位表 + 角速度↔码 + 累加和
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/Mczt/McztConfig.h        # 型号夹宪法（判到位阈值 / 驻留 / 时限 / 界面默认值——量程直读 McztVocab）
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/Mczt/McztRunSide.h       # 运行侧：两轴 meta + 意图 → 指令（buildFrame / withinTravel / startOf / stopOf）
        ${CMAKE_SOURCE_DIR}/include/Device/GMB/Mczt/McztDevice.h        # 官邸（造斗 + 解上行 + 报警日志 + 设备页直发）

        # 全局配置
        ${CMAKE_SOURCE_DIR}/include/AppConfig.h

        # 工作台：合集栏 + 设备页 + 任务页（含 Q_OBJECT，须经 AUTOMOC）
        ${CMAKE_SOURCE_DIR}/include/Workbench/Workbench.h      # 整个工作台的 C++ 那一半（外壳是同夹的 Workbench.qml）
        ${CMAKE_SOURCE_DIR}/include/Controls/qtquickcontrols2.conf # Quick Controls 的样式与字体（清单里挂一份，改了能看见）
        ${CMAKE_SOURCE_DIR}/include/Workbench/TaskPage.h       # 任务页的 C++ 那一半（值与零件）
        ${CMAKE_SOURCE_DIR}/include/Workbench/BeamCompassItem.h # 波束罗盘（QQuickPaintedItem，QML 里叫 BeamCompass）
        # 网口设备的连接参数（三台网口设备的官邸共用；住设备栈）
        ${CMAKE_SOURCE_DIR}/include/Device/Handle/PcapNetworkCard.h
        # 图表（include/Chart：C++ 的绘图件与它们的 QML 面同夹；包含一律全路径）
        # Base/ 2D 自绘底座（三张 2D 图继承它）
        ${CMAKE_SOURCE_DIR}/include/Chart/Base/QuickChartItem.h # 画布 + 导航 + 标签层
        ${CMAKE_SOURCE_DIR}/include/Chart/Base/SeriesChart.h    # 折线族（画布之上的一层）
        ${CMAKE_SOURCE_DIR}/include/Chart/Base/ChartThinning.h  # 抽稀的公用零件（自由函数，不进基类）
        ${CMAKE_SOURCE_DIR}/include/Chart/Base/ChartTicks.h     # 取刻度的公用零件（同上；基类不解析 double）
        # 三张 2D 图（脸在同夹的 XxxView.qml）
        ${CMAKE_SOURCE_DIR}/include/Chart/GMBAngleChart.h
        ${CMAKE_SOURCE_DIR}/include/Chart/Wind2DChart.h
        ${CMAKE_SOURCE_DIR}/include/Chart/WindBarbChart.h
        # Spec3D/ 3D 功率谱（VTK，另一套底座）
        ${CMAKE_SOURCE_DIR}/include/Chart/Spec3D/Spec3DChart.h  # 原 VTK3DBase（不是基类）
        ${CMAKE_SOURCE_DIR}/include/Chart/Spec3D/ColorMap.h     # 颜色图词汇（只有 3D 图用）

        # Task（编排层：任务对象与计划；协程库 DeviceCoro 住 Device/Base/——它是设备栈的调用面，编排只是消费者）
        ${CMAKE_SOURCE_DIR}/include/Task/TaskShape.h # 任务形状枚举（叶子头：任务页与罗盘共用，不拖设备栈）
        ${CMAKE_SOURCE_DIR}/include/Task/RunPlan.h
        ${CMAKE_SOURCE_DIR}/include/Task/AcqTask.h

        # Algorithm：两个题材各一夹，风 → 几何单向依赖
        # Geometry/ 几何底座：LinAlg ← SO3 ← 云台位形模型 / 站点标定
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Geometry/Matrix.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Geometry/SO3.h           # 朝向对象 + 流形工具 + 角量单位契约
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Geometry/GimbalModel.h   # Joint / GimbalModel / WorldModel / PanTiltModel
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Geometry/SiteCalibration.h
        # Wind/ 谱 → 风：GaussFit ← RadialWind；RangeGate ← WindProfile
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Wind/GaussFit.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Wind/RadialWind.h    # 谱 → 逐门径向风速 / CNR（零型号知识，两卡共用）
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Wind/RangeGate.h     # 距离门下标 → 斜距（风廓线与剖面图共用的唯一一处换算）
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Wind/WindProfile.h
)

# ============================================================
# 源文件
# ============================================================
set(SRC_FILES
        ${CMAKE_SOURCE_DIR}/src/LiDAR_DataACQ.cpp

        # 其余全部是纯头实现（设备栈 / 图表 / 编排 / 算法 / 工作台），没有别的 .cpp

)

# ============================================================
# 资源文件
# ============================================================
set(RES_FILES
        ${CMAKE_SOURCE_DIR}/resources/LiDAR_DataACQ.rc
)

qt_add_executable(LiDAR_DataACQ MANUAL_FINALIZATION WIN32
        ${INCLUDE_FILES}
        ${SRC_FILES}
        ${RES_FILES}
)

# ============================================================
# QML 模块
#
# **QML 住在它的 C++ 旁边**（用户定）：.qml 是脸、.h 是脑——官邸的两份 .qml 在型号夹里，族层的在
# 族层，绘图的在绘图件夹，工作台在 Workbench；没有脑的公共壳单独住 Controls。两者的契约（属性名 / 槽名 / URL）只在彼此
# 之间成立，放一起改才是一处改。
# **一个扁平模块 `Lidar`，文件名带型号前缀**（SqafConnection / McztControl…）：QML 模块的类型名
# 是全局的，子目录里的同名文件（两台云台各一份 ConnectionSection.qml）会撞车；用前缀换取
# 「公共件与官邸自己的 QML 互相 import 得到」这件事，比一夹一模块省事得多。
# **资源路径压平**：下面的循环给每份 .qml 设别名 = 裸文件名，于是不管源码住哪个夹，资源里都在
# qrc:/qt/qml/Lidar/ 这一层——官邸那几份由 Loader 按 URL 加载（qrc:/qt/qml/Lidar/XxxYyy.qml），
# 公共件按类型名直接用，叶子壳（IntField 用 ValueField 之类）靠同目录隐式导入、不必 import Lidar。
# ============================================================
set(LIDAR_QML_FILES
        # ── 公共壳（include/Controls）：全仓的输入词汇，没有 C++ 脑，官邸页 / 任务页 / 控件条都在用 ──
        include/Controls/Section.qml       # 可折叠分区
        # 输入框族（契约与判据写在 ValueField.qml 头注）
        include/Controls/FieldRow.qml      # 一行：提示词 + 一个输入框
        include/Controls/FieldStrip.qml    # 几个框并排一行，提示词在上
        include/Controls/ValueField.qml    # 公共壳：两段式校验 + 提交/复原 + text 不绑定
        include/Controls/BoolField.qml     # 勾选框
        include/Controls/ChoiceField.qml   # 下拉框
        include/Controls/SliderField.qml      # 单值滑块
        include/Controls/RangeSliderField.qml # 双头滑块
        include/Controls/IntField.qml      # 整数
        include/Controls/RealField.qml     # 实数
        include/Controls/IPv4Field.qml     # IPv4（值是字符串）
        include/Controls/MacField.qml      # MAC（值是字符串）
        include/Controls/PathField.qml     # 本机路径：只读显示 + 浏览（选文件夹 / 选文件），值是 url
        # ── 工作台（include/Workbench）──
        include/Workbench/LogSection.qml    # 右栏最后一块：本台设备的日志
        include/Workbench/DevicePage.qml    # 一页：左绘图区、右分区栏
        include/Workbench/TaskPage.qml      # 采集任务页（**任务页 QML 契约的唯一事实源**写在它的头注）
        include/Workbench/SaveSection.qml   # 任务页的「落盘」分区：本地 + 预上传（SFTP）
        include/Workbench/Workbench.qml     # 外壳：合集栏 + 页面栈（**外壳契约的唯一事实源**写在它的头注）
        include/Workbench/CollectionTab.qml # 合集栏上的一个标签
        # ── 设备栈 ──
        # 云台族（两台云台共用的那整块分区「状态与定位」：读数 + 标定 + 两种前往 + 停止）与它的绘图区
        include/Device/GMB/GimbalSection.qml
        include/Device/GMB/GimbalCharts.qml     # 云台族的绘图区（就一张）
        # 网口设备共用的连接表单（铭辰云台 / 国实卡 / 国耀卡三台；值在 PcapNetworkCard.h）
        include/Device/Handle/PcapCard.qml
        # 视强云台
        include/Device/GMB/Sqaf/SqafConnection.qml
        include/Device/GMB/Sqaf/SqafControl.qml
        # 铭辰云台
        include/Device/GMB/Mczt/McztConnection.qml
        include/Device/GMB/Mczt/McztControl.qml
        # 两张采集卡
        include/Device/DAQ/Hfnl/HfnlConnection.qml
        include/Device/DAQ/Hfnl/HfnlControl.qml
        include/Device/DAQ/Hfnl/HfnlCharts.qml
        include/Device/DAQ/LidarQ/LidarQConnection.qml
        include/Device/DAQ/LidarQ/LidarQControl.qml
        include/Device/DAQ/LidarQ/LidarQCharts.qml
        # ── 绘图件（include/Chart）：每张图自己怎么摆归各自的 View，官邸只负责摆标签页 ──
        include/Chart/ChartHolder.qml        # 把 C++ 造的绘图 item 挂进场景（只换 parent，不归 QML 删）
        include/Chart/ChartTabs.qml          # 几张图进标签页（标题在这儿给——图表不是控件，没有自己的标题）
        include/Chart/AngleView.qml          # 云台角度图（无控件条；脑是 GMBAngleChart.h）
        include/Chart/Wind2DView.qml         # 风速 | CNR 剖面
        include/Chart/WindBarbView.qml       # 风羽图
        include/Chart/Spec3D/Spec3DView.qml  # 3D 功率谱（VTK 画布 + 控件条；主题与可见性也由它推给 C++）
)
foreach(_qml IN LISTS LIDAR_QML_FILES)
    get_filename_component(_name "${_qml}" NAME)
    set_source_files_properties("${_qml}" PROPERTIES QT_RESOURCE_ALIAS "${_name}")
endforeach()
qt_add_qml_module(LiDAR_DataACQ
        URI Lidar
        VERSION 1.0
        # **前缀写死**：本机 Qt 6.11 的默认前缀是 "/"（文档说的是 /qt/qml），资源会落在
        # :/Lidar/… —— 而引擎默认的 QML 导入路径只含 :/qt/qml，于是 import Lidar 找不到、
        # 按 URL 加载也对不上。别赌默认值，钉死。
        RESOURCE_PREFIX "/qt/qml"
        QML_FILES ${LIDAR_QML_FILES}
)

# Quick Controls 的样式与字体：Qt 按 :/qtquickcontrols2.conf 这个固定名字找，故改名摆到资源根。
# **控件字体非在这儿设不可**——它来自样式（QQuickTheme）而不是 QGuiApplication::font，见那个文件的头注。
set_source_files_properties(include/Controls/qtquickcontrols2.conf PROPERTIES QT_RESOURCE_ALIAS qtquickcontrols2.conf)
qt_add_resources(LiDAR_DataACQ "controls_conf" PREFIX "/" FILES include/Controls/qtquickcontrols2.conf)

# ── 生成启动脚本（自动收集 CMAKE_PREFIX_PATH 下所有 bin 目录）─
set(DLL_PATHS "")
foreach(prefix ${CMAKE_PREFIX_PATH})
    string(REPLACE "/" "\\\\" win_prefix "${prefix}")
    if(EXISTS "${prefix}/bin")
        set(DLL_PATHS "${win_prefix}\\bin;${DLL_PATHS}")
    endif()
endforeach()

set(RUN_SCRIPT_CONTENT "@echo off\r\nset \"PATH=${DLL_PATHS}%PATH%\"\r\nstart \"\" \"${CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE}/LiDAR_DataACQ.exe\"\r\n")
file(WRITE "${CMAKE_BINARY_DIR}/run_LiDAR_DataACQ.cmd" "${RUN_SCRIPT_CONTENT}")

find_package(OpenMP)
if (OpenMP_CXX_FOUND)
    target_link_libraries(LiDAR_DataACQ PRIVATE OpenMP::OpenMP_CXX)
endif ()

# NOMINMAX 阻止 Windows 头文件定义 min/max 宏（否则与 std::min / std::max 及同名成员冲突）
target_compile_definitions(LiDAR_DataACQ PRIVATE NOMINMAX)
# QT_NO_KEYWORDS：不让 Qt 把 emit / signals / slots / foreach / forever 定义成宏。
# 这几个都是**小写的普通单词**，被定义成宏之后谁拿它当名字谁倒霉——实测踩过：一个回调形参起名
# emit，它是空宏，形参名和那次调用一起被预处理器吃掉，编得过、不报警、整张风羽图一根不画。
# 关掉之后那类名字就是普通标识符；本仓库一律写 Q_EMIT / Q_SIGNALS / Q_SLOTS（写了小写的会编不过）。
target_compile_definitions(LiDAR_DataACQ PRIVATE QT_NO_KEYWORDS)
# 两个 VTK 自己留的开关：定义之后，VTK 的头不再替我们关警告。
# vtkWin32Header.h 与 vtksys/Configure.h 在 MSVC 下会在文件作用域写一串
# `#pragma warning(disable : 4244 4305 4309 …)`，没有 push / pop；VTK 的目录虽是 /external:I，这些 pragma
# 照样漏出来（实测）——同一个翻译单元里，排在第一个 VTK 头之后的代码，「截断 / 可能丢数据」这几类
# 警告就都不报了，而本工程的主翻译单元几乎全在 VTK 头之后。
# 与下面的 /W4 是一对：没有这两个宏，级别提得再高，VTK 头之后的代码这几类也照样不报。
# 残余：vtkWin32Header.h 里另有两行不受开关管的 disable（C4311 / C4312，指针与 32 位整数互转），照旧被关。
target_compile_definitions(LiDAR_DataACQ PRIVATE VTK_DISPLAY_WIN32_WARNINGS vtksys_NO_WARNING_DISABLE)

# Qt 6.11.0 要求 MSVC 显式开启 __cplusplus 宏
# /utf-8 解决中文注释编码警告 (C4819)
# /W4：本工程自己的代码以它为准，保持零警告（用户定）。**非写不可**——CMake 3.15 起不再替 MSVC 默认加
#   /W3，不写就是编译器自己的缺省 /W1，「截断 / 可能丢数据」那几类（C4244 / C4305 …）要 /W2 以上才报。
#   库头（Qt / VTK / pcap / libserialport）是 /external:I + /external:W0，不归这一行管：它们自己的警告
#   照旧不出声。moc / qrc / 类型注册这几份生成代码归这一行管（实测零警告）；qmlcache 那批另见下面。
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(LiDAR_DataACQ PRIVATE /Zc:__cplusplus /utf-8 /W4)

    # qmlcachegen 由 .qml 生成的 C++ 不是我们写的：其中一份（RangeSliderField）会让 Qt 头里的模板在**优化
    # 阶段**报 C4702「无法访问的代码」（`if constexpr … return` 之后的那几行）。这是后端警告，/external:W0
    # 管不住它（微软文档里明写的限制），故只对这批生成文件关掉这一条；我们自己的翻译单元不受影响。
    get_target_property(_lidar_sources LiDAR_DataACQ SOURCES)
    foreach(_src IN LISTS _lidar_sources)
        if(_src MATCHES "/[.]rcc/qmlcache/")
            set_source_files_properties("${_src}" PROPERTIES COMPILE_OPTIONS "/wd4702")
        endif()
    endforeach()
endif()

target_include_directories(LiDAR_DataACQ PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        # **QML_ELEMENT 要的**：qt_add_qml_module 生成的注册文件按**裸文件名** `#include <X.h>`
        # 找声明类型的那个头（见 build/lidar_dataacq_qmltyperegistrations.cpp），找不到就只留一行
        # 的 __has_include 假分支、编译期报"未声明的标识符"。BeamCompassItem.h 住这儿。
        ${CMAKE_SOURCE_DIR}/include/Workbench
)

target_link_libraries(LiDAR_DataACQ PRIVATE
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::QuickDialogs2
        NPCap::wpcap
        NPCap::Packet
        libserialport::libserialport
        ${VTK_LIBRARIES}
)

vtk_module_autoinit(
        TARGETS LiDAR_DataACQ
        MODULES ${VTK_LIBRARIES}
)

qt_finalize_executable(LiDAR_DataACQ)

# ============================================================
# 循环包含检测（自定义目标，不参与默认构建）
# 用法: cmake --build build --target check_cycles
# ============================================================
# **不要写 REQUIRED**：这个目标与默认构建无关，只是个诊断工具，却因 REQUIRED 而能让
# **整个 configure 失败**、主程序跟着编不了。
# 实际踩到过：Python 被误卸载后，缓存里成了 _Python3_EXECUTABLE-NOTFOUND，一改 CMakeLists 触发
# 重配置就炸。故这行按 QUIET 写——**附属工具不该对主程序有否决权**。
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_FOUND)
    add_custom_target(check_cycles
        COMMAND ${Python3_EXECUTABLE} C:/CPPLibrary/check_cycles.py ${CMAKE_SOURCE_DIR}/include
        COMMENT "检查头文件循环包含..."
        VERBATIM
    )
else()
    message(STATUS "未找到 Python3，跳过 check_cycles 目标（不影响主程序构建）")
endif()
