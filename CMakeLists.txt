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

        # Protocol 层（协议处理器：基类 + 各协议 framing/RX 一体；Session 原样喂字节 → 裁决 Accept/Reject/Drop）
        ${CMAKE_SOURCE_DIR}/include/Protocol/ProtocolProcessor.h   # 基类 + 裁决类型 Verdict/Processed
        ${CMAKE_SOURCE_DIR}/include/Protocol/PelcoD.h   # Pelco-D（TX build* + RX feed，SerialSession 用）
        ${CMAKE_SOURCE_DIR}/include/Protocol/DAQNet.h   # IP/UDP/ARP（出向 buildUDPPacket + RX feed，PcapSession 用）

        # Task 层（TaskBase 契约 + 各 Task 子类，各含自己的 Result；命令载荷格式随 Task）
        ${CMAKE_SOURCE_DIR}/include/Task/TaskBase.h
        ${CMAKE_SOURCE_DIR}/include/Task/DAQFrame.h    # DAQ 帧数据定义（谱格式 + 包字节）
        ${CMAKE_SOURCE_DIR}/include/Task/SleepWire.h   # 睡眠命令线格式
        ${CMAKE_SOURCE_DIR}/include/Task/GMBTask.h
        ${CMAKE_SOURCE_DIR}/include/Task/DAQTask.h
        ${CMAKE_SOURCE_DIR}/include/Task/SleepTask.h

        # Device 栈：基类三部曲（Session←Handle←Device，一层一文件）在根
        ${CMAKE_SOURCE_DIR}/include/Device/SessionBase.h
        ${CMAKE_SOURCE_DIR}/include/Device/HandleBase.h
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase.h
        # Device 栈：具体三件套按设备切片收子夹（夹内箭头 Device→Handle→Session 单向向下）
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialSession.h # 含 SerialPortInfo / GMBParams / 端口枚举
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialHandle.h
        ${CMAKE_SOURCE_DIR}/include/Device/Serial/SerialDevice.h
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapSession.h     # 含 NetworkInterfaceInfo / DAQParams / 网卡枚举
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapHandle.h
        ${CMAKE_SOURCE_DIR}/include/Device/Pcap/PcapDevice.h
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/SleepSession.h   # 含 SleepParams
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/SleepHandle.h
        ${CMAKE_SOURCE_DIR}/include/Device/Sleep/SleepDevice.h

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

        # RUN
        ${CMAKE_SOURCE_DIR}/include/RUNManager/RunCoro.h
        ${CMAKE_SOURCE_DIR}/include/RUNManager/RunPlan.h
        ${CMAKE_SOURCE_DIR}/include/RUNManager/RUNManager.h

        # Algorithm（按服务拆分的静态算法集，原 LidarToolkit）
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Matrix.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/SO3.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/GaussFit.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/WindProfile.h
        ${CMAKE_SOURCE_DIR}/include/Algorithm/SiteCalibration.h

        # Frame
        ${CMAKE_SOURCE_DIR}/include/FrameProcessor/ProcessTask.h
        ${CMAKE_SOURCE_DIR}/include/FrameProcessor/FrameProcessor.h
        ${CMAKE_SOURCE_DIR}/include/FrameProcessor/FrameSaver.h
)

# ============================================================
# 源文件
# ============================================================
set(SRC_FILES
        ${CMAKE_SOURCE_DIR}/src/LiDAR_DataACQ.cpp

        # Dock 面板：纯头实现（DAQ/GMB/RUN/PLTDock.h，无 .cpp）
        # 图表 widget（DockWidget/ChartWidget 子目录，纯头实现，无 .cpp）

        # RUN（RUNManager 现为 header-only，无 .cpp）

        # Frame / Algorithm（FrameProcessor / FrameSaver / 五个算法头现为 header-only，无 .cpp）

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
        ${CMAKE_SOURCE_DIR}/include/Task
        ${CMAKE_SOURCE_DIR}/include/Device
        ${CMAKE_SOURCE_DIR}/include/GMB
        ${CMAKE_SOURCE_DIR}/include/RUNManager
        ${CMAKE_SOURCE_DIR}/include/FrameProcessor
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
