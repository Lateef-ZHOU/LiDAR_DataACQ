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
        "C:/CPPLibrary/QCustomPlot"
        "C:/CPPLibrary/libserialport"
)

# 寻找依赖
find_package(Qt6 REQUIRED COMPONENTS
        Widgets
)

# libserialport（同步阻塞串口 I/O，取代 Qt6::SerialPort；安装自带 CMake 包，imported target 携带头/库/配置映射）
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
        InteractionStyle
)
find_package(VTK REQUIRED COMPONENTS ${VTK_COMPONENTS})
find_package(QCustomPlot REQUIRED)

# ============================================================
# 头文件
# ============================================================
set(INCLUDE_FILES
        # 参数对象
        ${CMAKE_SOURCE_DIR}/include/Params/LenientValidator.h
        ${CMAKE_SOURCE_DIR}/include/Params/ParamForLineEdit.h
        ${CMAKE_SOURCE_DIR}/include/Params/DualParamForLineEdit.h
        ${CMAKE_SOURCE_DIR}/include/Params/RangeForLineEdit.h
        ${CMAKE_SOURCE_DIR}/include/Params/ListForComboBox.h
        ${CMAKE_SOURCE_DIR}/include/Params/ParamForCheckBox.h
        ${CMAKE_SOURCE_DIR}/include/Params/ParamForSlider.h
        ${CMAKE_SOURCE_DIR}/include/Params/RangeForSlider.h

        # Device 栈：基类两部曲（协议栈 HandleBase.h + 设备 DeviceBase.h，文件名对仗
        #   ——四十六修三单模板根：Handle<ParamT,ConnT> [QThread 直系] ← 具体 XxxHandle
        #   [Q_OBJECT，connectionChanged 虚派发信号 moc 兑现]；非模板基类死）
        ${CMAKE_SOURCE_DIR}/include/Device/HandleBase.h        # Handle<>（conn 四口 + RX/TX 两裁决）+ RXRuling/TXRuling + DataCallback 底座词汇
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceCoro.h        # 协程调用面（DeviceCoro + RunAwaiter：主动知识宿主——命令衍生 + 自持看门狗）
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase.h
        ${CMAKE_SOURCE_DIR}/include/Device/RunBase.h           # 运行层契约：Collector/RunSpec 两基类 + DoneFn/DeviceLock/RunState/RunSpecLike
        # Device 栈：具体三件套（Session/Handle/Device 均已很薄）按设备切片各合一文件收子夹；
        # 协议政策（成帧/信封/甄别/组包）归各族 Handle（协议处理器家族已随通路重划处决）；
        # UI 组合框需要的 Info 结构 + 枚举函数单独拆轻量文件，不随主文件拖进 Device 依赖。
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialProtocol.h # PelcoFrame（Pelco-D 帧 + kindOf 甄别）+ SerialPortInfo + availablePorts（原 SerialInfo.h，二十一裁改名）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialDevice.h # 串口族连接层：SerialParams + SerialHandle（四原语 + onRX 成帧 + onTX 信封——帧词汇取 SerialProtocol）；运动参数已归型号夹
        # Serial 型号层（sqaf 云台）：中间 4 字节的高层协议（词汇/角↔码/应答语义）随官邸走
        # （型号 UI 模块 SqafGMB 已裁撤：页 + 测试协程并回 GMBDock；云台暂无图，无处理器可归官邸）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/sqafGMB/SqafConfig.h     # 型号夹宪法（常量店独立成文件——夹内皆可读）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/sqafGMB/SqafRunSide.h  # 运行侧：SqafVocab 收发词汇典 + SqafMoveMeta + SqafCollector + SqafSpec
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/sqafGMB/SqafDevice.h     # 型号官邸（kModel + 主动知识公开口 + onRX 语义/判到位 + 词汇表/直发口 send*）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapProtocol.h   # 网络协议词汇底座（值对象 + 帧族 + Filter 谓词 + kindOf）+ NetworkInterfaceInfo + availableInterfaces（原 PcapInfo.h，二十一裁改名）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapDevice.h     # 数采族连接层：PcapParams + PcapHandle（四原语 + onRX 甄别 + onTX 组包 + ARP 学习）；采集参数已归型号夹
        # Pcap 型号层（国实卡 hfnlDAQ）：型号知识收子夹——官邸 + 任务/帧定义 + 帧处理器
        # （型号 UI 模块 HfnlDAQ 已裁撤：页归 DAQDock、六图挂载归 AppWindow、处理器归官邸值持有）
        # 采集卡的共同语言（**不在 Pcap/ 下**：那一层分的是连接机制，而"采集卡"是另一根轴
        # ——mcztGMB 就是走同一套 pcap/UDP 的云台，见 AcqMeta.h 头注）
        ${CMAKE_SOURCE_DIR}/include/Device/Acq/AcqMeta.h                 # 采集上下文（save/session/tag/world/phase/frameTime + 路径辅助）+ ProfilePhase
        ${CMAKE_SOURCE_DIR}/include/Device/Acq/AcqSaver.h                # 落盘：功率谱 / 径向风 / 风廓线（rawData 那条已处决）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/hfnlDAQ/HfnlRunSide.h    # 运行侧：常量店 + HfnlCollector + HfnlSpec（互咬一簇，与官邸分家断环；AcqMeta 已迁 Device/Acq/）
        # （HfnlTask.h 已裁撤：makeResult 虚派发点上移设备后任务收敛为族级具体 PcapTask，HfnlResult 迁官邸文件）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/hfnlDAQ/HfnlDevice.h     # 型号官邸（makeSpec + onCollected 投帧 + sendParams + 值持有处理器）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/hfnlDAQ/HfnlProcessor.h  # 处理器（原 FrameProcessor）：频谱 + 风廓线累积 + 六路数据汇 + 3D 上壳（随卡走）
        # （HfnlSaver.h 已删：saveRadialWind 查明只有"通道名"是型号知识，而通道名本就是参数——整条上迁 AcqSaver，型号夹不再有落盘）
        # Pcap 型号层（国耀卡 lidarqDAQ）：常发流采集卡——无启动命令，靠帧号 + 包序重组整帧
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/lidarqDAQ/LidarQRunSide.h # 运行侧：协议常量 + LidarQGeometry（两卡预设） + LidarQCollector + LidarQSpec
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/lidarqDAQ/LidarQDevice.h  # 型号官邸（makeSpec + onCollected 投帧 + 累积时间直发口 + 值持有处理器）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/lidarqDAQ/LidarQProcessor.h # 处理器：抽谱（quint16 加宽，不 swap）+ 径向风 + 风廓线 + 三路数据汇（物理常量占位待实测）
        # Pcap 型号层（MCZT46 电机云台 mcztGMB）：走同族 pcap/UDP 的**云台**——正因为它，
        # 采集词汇不能挂 Pcap 族根（见 Device/Acq/AcqMeta.h 头注）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/mcztGMB/McztVocab.h      # 协议实现层：EB90/146F 帧常量 + AxisCmd 位表 + 角速度↔码 + 累加和
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/mcztGMB/McztConfig.h     # 型号夹宪法（判到位阈值 / 两档时限 / UI 默认值——量程直读 McztVocab，不开第二本账）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/mcztGMB/McztRunSide.h    # 运行侧：McztMoveMeta（8 字段对着线上 8 槽）+ buildFrame + McztCollector + McztSpec
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/mcztGMB/McztDevice.h     # 型号官邸（make* 规格出口族直接返 Spec + 告警复位/标零直发口 + 常态灶实时角度 + kModel）
        # （Sleep 伪设备整族已退役 [二十四裁]——沉降等待改 SleepAwaiter，住 DeviceCoro.h。）

        # 全局配置
        ${CMAKE_SOURCE_DIR}/include/AppConfig.h
        ${CMAKE_SOURCE_DIR}/include/AppWindow.h
        ${CMAKE_SOURCE_DIR}/include/Widgets/AppStatusBar.h
        ${CMAKE_SOURCE_DIR}/include/Widgets/RangeSlider.h

        # Dock 面板（DockWidget 下统一收纳；各自自包含：build tab + PMF 接线；含 Q_OBJECT，须经 AUTOMOC）
        ${CMAKE_SOURCE_DIR}/include/DockWidget/DAQDock.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/GMBDock.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/RUNDock.h
        # 图表 widget（DockWidget/ChartWidget 子目录）
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/NoRollInteractorStyle.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/VTK3DController.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/VTKTab.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/QCP2DBase.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/WindBarbPlottable.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/WindBarbChart.h

        # RUN（协程库 DeviceCoro 已出栈归 Device/ 根——设备栈的调用面，编排只是消费者）
        ${CMAKE_SOURCE_DIR}/include/RUNManager/RunPlan.h
        ${CMAKE_SOURCE_DIR}/include/RUNManager/RUNManager.h

        # Algorithm（按服务拆分的静态算法集，原 LidarToolkit）
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Matrix.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/SO3.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/GaussFit.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/RadialWind.h    # 谱 → 逐门径向风速/CNR（原 HfnlWorker 私有静态，零型号知识故归位算法层，两卡共用）
        ${CMAKE_SOURCE_DIR}/include/Algorithm/WindProfile.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/SiteCalibration.h
        # （原 include/FrameProcessor/ 夹已解散：ProcessTask/FrameSaver 前缀化迁 hfnlDAQ，见上）
)

# ============================================================
# 源文件
# ============================================================
set(SRC_FILES
        ${CMAKE_SOURCE_DIR}/src/LiDAR_DataACQ.cpp

        # Dock 面板：纯头实现（DAQ/GMB/RUN/PLTDock.h，无 .cpp）
        # 图表 widget（DockWidget/ChartWidget 子目录，纯头实现，无 .cpp）

        # RUN（RUNManager 现为 header-only，无 .cpp）

        # hfnlDAQ 处理层 / Algorithm（HfnlProcessor / HfnlSaver / 五个算法头现为 header-only，无 .cpp）

        # Status

        # Widgets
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

# NOMINMAX 阻止 Windows 头文件定义 min/max 宏，避免与 ParamForLineEdit 成员函数冲突
target_compile_definitions(LiDAR_DataACQ PRIVATE NOMINMAX)

# Qt 6.11.0 要求 MSVC 显式开启 __cplusplus 宏
# /utf-8 解决中文注释编码警告 (C4819)
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(LiDAR_DataACQ PRIVATE /Zc:__cplusplus /utf-8)
endif()

target_include_directories(LiDAR_DataACQ PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/include/Params
        ${CMAKE_SOURCE_DIR}/include/Params/Composite
        ${CMAKE_SOURCE_DIR}/include/Widgets
        ${CMAKE_SOURCE_DIR}/include/DockWidget
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget
        ${CMAKE_SOURCE_DIR}/include/Device
        ${CMAKE_SOURCE_DIR}/include/RUNManager
)

target_link_libraries(LiDAR_DataACQ PRIVATE
        Qt6::Widgets
        QCustomPlot::qcustomplot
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
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(check_cycles
    COMMAND ${Python3_EXECUTABLE} C:/CPPLibrary/check_cycles.py ${CMAKE_SOURCE_DIR}/include
    COMMENT "检查头文件循环包含..."
    VERBATIM
)
