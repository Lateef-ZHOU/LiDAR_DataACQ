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
        "C:/CPPLibrary/Qt/6.11.1/${QT_COMPILER_SUFFIX}"
        "C:/CPPLibrary/NPCap"
        "C:/CPPLibrary/VisualizationToolkit"
        "C:/CPPLibrary/QCustomPlot"
        "C:/CPPLibrary/QCoro"
        "C:/CPPLibrary/libserialport"
)

# 寻找依赖
find_package(Qt6 REQUIRED COMPONENTS
        Widgets
)

# libserialport（同步阻塞串口 I/O，取代 Qt6::SerialPort；安装自带 CMake 包，imported target 携带头/库/配置映射）
find_package(libserialport REQUIRED)
find_package(QCoro6 REQUIRED COMPONENTS Core)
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

        # Device 栈：基类四部曲（收集器契约 + Session←Handle←Device，一层一文件）+ 协议处理器基类（Session 用）在根
        ${CMAKE_SOURCE_DIR}/include/Device/ProtocolBase.h # 基类 + 裁决类型 Verdict/Processed + 契约层 Protocol<ParamT>
        ${CMAKE_SOURCE_DIR}/include/Device/CollectorBase.h     # CollectorBase 收集器契约 + FramePtr（原 TaskBase.h——Task 类已删：meta 拉模式，operation-state 归 RunState（DeviceBase.h））
        ${CMAKE_SOURCE_DIR}/include/Device/SessionBase.h
        ${CMAKE_SOURCE_DIR}/include/Device/HandleBase.h
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceCoro.h        # 协程调用面（DeviceCoro + RunAwaiter：契约面向派生方，本件面向调用方）
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase.h
        # Device 栈：具体三件套（Session/Handle/Device 均已很薄）按设备切片各合一文件收子夹；
        # 协议处理器（SerialProtocol/PcapProtocol）与收集器随各自设备同夹；UI 组合框需要的 Info 结构 + 枚举
        # 函数单独拆轻量文件（连接参数 Params 同住），不随主文件拖进 Device 依赖。
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialInfo.h   # SerialPortInfo + SerialParams + availablePorts（UI 轻量入口）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialDevice.h # SerialSession + SerialHandle + SerialDevice（别名族根 = Device<SerialHandle, SerialCollector>，空继承级不留）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialProtocol.h # 传输协议（只管信封：FF/地址/校验和；词汇/语义归官邸——对齐 Pcap 分层）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialCollector.h # 族级收集器（Angle/Direc 判据逻辑；原 SerialTask.h——任务类已删，判据参数进官邸规格闭包）
        # Serial 型号层（sqaf 云台）：中间 4 字节的高层协议（词汇/角↔码/应答语义）随官邸走
        # （型号 UI 模块 SqafGMB 已裁撤：页 + 测试协程并回 GMBDock；云台暂无图，无处理器可归官邸）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/sqafGMB/SqafConfig.h     # 型号夹宪法（常量店独立成文件——夹内皆可读）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/sqafGMB/SqafDevice.h     # 型号官邸（kModel + 双工厂 + 词汇表/直发口 send* + parseData + 停机命令）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapProtocol.h         # IP/UDP/ARP 传输协议（信封 wrap + RX feed + ARP 应答）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapCollector.h  # 族级交付词汇 PcapCollector + PcapAcqMeta（原 PcapTask.h——任务类已删，meta 由协程自持）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapInfo.h       # NetworkInterfaceInfo + PcapParams + availableInterfaces（UI 轻量入口）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapDevice.h     # PcapSession + PcapHandle + PcapDevice（别名族根 = Device<PcapHandle, PcapCollector>，空继承级不留）
        # Pcap 型号层（国实卡 hfnlDAQ）：型号知识收子夹——官邸 + 任务/帧定义 + 帧处理器
        # （型号 UI 模块 HfnlDAQ 已裁撤：页归 DAQDock、六图挂载归 AppWindow、处理器归官邸值持有）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/hfnlDAQ/HfnlConfig.h     # 型号夹宪法（常量店独立成文件——夹内皆可读、夹外不可及）
        # （HfnlTask.h 已裁撤：makeResult 虚派发点上移设备后任务收敛为族级具体 PcapTask，HfnlResult 迁官邸文件）
        # （HfnlProcessTask.h 已处决：载体与采集参数重复，管线直接消费 (FramePtr, PcapAcqMeta) 二元组）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/hfnlDAQ/HfnlDevice.h     # 型号官邸（HfnlCollector 收集器 + 三私有虚(meta 拉模式) + 投帧口 submitFrame + sendParams + 值持有处理器）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/hfnlDAQ/HfnlProcessor.h  # 处理器（原 FrameProcessor）：频谱 + 风廓线累积 + 六路数据汇 + 3D 上壳（随卡走）
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/hfnlDAQ/HfnlSaver.h      # 落盘服务（全静态 + 异步；原 FrameSaver——存 HOM/CDL 径向风，实为型号知识）
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/SleepDevice.h   # SleepSession + SleepHandle + SleepDevice
        # Sleep 型号层（stdSleep：虚拟设备，"厂商"即 C++ 标准库 std::cv/chrono）——结构对仗真实设备
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/stdSleep/SleepProtocol.h # 睡眠协议全典（identity 处理器 + 毫秒数词典 + SleepParams 空占位）
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/stdSleep/SleepCollector.h # 睡眠收集器（原 SleepTask.h——任务类已删）
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/stdSleep/StdSleepConfig.h # 型号夹宪法（常量店独立成文件）
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/stdSleep/StdSleepDevice.h # 型号官邸（三私有虚——meta=毫秒数拉模式）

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
        QCoro6::Core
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
