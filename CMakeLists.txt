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
        Widgets
        Qml
        Quick
        QuickControls2
        QuickWidgets
        # QtQuick.Dialogs（DirPicker 的选文件夹对话框）——只为拖上它那个 QML 插件
        QuickDialogs2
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
        GUISupportQtQuick   # QQuickVTKItem：3D 面板改成 QQuickItem（2026-09-21 迁 QML）
        InteractionStyle
)
find_package(VTK REQUIRED COMPONENTS ${VTK_COMPONENTS})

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

        # ── Device 栈 ─────────────────────────────────────────────────────────
        # 目录这一层按**活跃度**分（2026-09-06 重排）：已成型的机制收进 DeviceBase/ 封仓，
        # 还在改的型号夹直属 Device/ 摆在跟前。**设备族不占目录层**——族名由 xxxDAQ / xxxGMB
        # 后缀自带；**连接方式也不占**——它如今只是 Device<> 的一个模板实参，mcztGMB 这台云台
        # 与两张采集卡共用 pcap 就是明证（旧的 Pcap/ 与 Serial/ 两层遂撤销）。
        # 机制四件（分层：连接契约 → 运行契约 → 设备实现 → 协程编排）：
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/HandleBase.h    # Handle<ParamT,ConnT>（conn 四口 + RX/TX 两裁决）+ RXRuling/TXRuling + DataCallback
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/SoleOwner.h     # 独持强份额、只交弱观测（等待器的组合与账本共用）
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/RunBase.h       # 运行层契约：Collector 基类 + CollectorLike 钉扣 + DoneFn / DeviceLock / NoWatchdogMs
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/DeviceBase.h    # DeviceBase 锁层 + Device<HandleT,CollectorT>（run 状态单槽 State + 看门狗 + start）
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/DeviceCoro.h    # 协程调用面（DeviceCoro + RunAwaiter 名单化 + SleepAwaiter + TryLock）
        # 两套连接机制（协议词汇 + Handle 各一对）：协议政策（成帧/信封/甄别/组包）归各自 Handle；
        # UI 组合框要的 Info 结构 + 枚举函数随协议文件走，不拖进设备依赖。
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/RxTime.h         # 到料时刻一个词：Handle 交出 / Collector 收下，两层共用的叶子
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/DeviceLog.h      # 本台设备日志（50 条环形数组；post 跨线程安全，含 Q_OBJECT）
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/SerialProtocol.h # PelcoFrame（Pelco-D 帧 + kindOf 甄别）+ SerialPortInfo + availablePorts
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/SerialHandle.h   # 串口连接机制：SerialParams + SerialHandle（四原语 + onRX 成帧 + onTX 信封）
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/PcapProtocol.h   # 网络协议词汇底座（值对象 + 帧族 + Filter 谓词 + kindOf）+ NetworkInterfaceInfo
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/PcapHandle.h     # 网络连接机制：PcapParams + PcapHandle（四原语 + onRX 甄别 + onTX 组包 + ARP 学习）
        # 设备族两层（各一文件：非模板族基供编排层擦除 + 模板族层写一次族级样板）——
        # 链 DeviceBase → 族基 → Device<H,C,族基> → 官邸；顺序的三条约束见 GMBDevice.h 头注。
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceHub.h    # 装配根：值持有全部具体官邸，两级出借（型号级给 UI / 族级给编排层）
        ${CMAKE_SOURCE_DIR}/include/Device/DAQWorker.h
        ${CMAKE_SOURCE_DIR}/include/Device/DAQCollector.h  # 采集卡族收集器标签：无成员无读口，纯类型（挡住 consume 两只斗传反）
        ${CMAKE_SOURCE_DIR}/include/Device/GMBCollector.h  # 云台族收集器契约：measured() 实测作动量（叶子，只拉 RunBase+SO3）
        ${CMAKE_SOURCE_DIR}/include/Device/GMBDevice.h  # 云台族：GMBDeviceBase（collectorFor / model）+ GMBDevice<H>（可变点 makeMoveCollector）
        ${CMAKE_SOURCE_DIR}/include/Device/DAQDevice.h  # 采集卡族：DAQDeviceBase（acquire）+ DAQDevice<H,C>（可变点 makeAcqCollector）
        # 采集卡族的共同语言（不进任一型号夹：两张卡都用它）
        ${CMAKE_SOURCE_DIR}/include/Device/Acq/AcqSaver.h              # 落盘：功率谱 / 径向风 / 风廓线 + 三个路径格式化口
        # ── 型号夹（每夹三件套：词汇典 / 运行侧[常量 + 运动或采集参数 + 收集器] / 官邸；
        #    处理器随卡走，云台暂无图故无处理器）──────────────────────────────────────
        # sqafGMB：Pelco-D 串口云台。中间 4 字节的高层协议（词汇 / 角↔码 / 应答语义）随官邸走。
        ${CMAKE_SOURCE_DIR}/include/Device/sqafGMB/SqafConfig.h        # 型号夹宪法（常量店独立成文件——夹内皆可读）
        ${CMAKE_SOURCE_DIR}/include/Device/sqafGMB/SqafRunSide.h       # 运行侧：SqafVocab 收发词汇典 + SqafMoveMeta + 意图 → 指令
        ${CMAKE_SOURCE_DIR}/include/Device/sqafGMB/SqafDevice.h        # 官邸（kModel + 规格出口 + 常态灶实时角度 + 直发口 send*）
        # hfnlDAQ：国实卡。一次 run 收满一张谱（durationSec 是卡自己的积分时长，兼算看门狗）。
        ${CMAKE_SOURCE_DIR}/include/Device/hfnlDAQ/HfnlRunSide.h       # 运行侧：常量店 + HfnlCollector（命令 / 时限 / 攒料判齐 / 造下一只）
        ${CMAKE_SOURCE_DIR}/include/Device/hfnlDAQ/HfnlDevice.h        # 官邸（makeCollector + onCollected 投帧 + sendParams + 值持有处理器）
        ${CMAKE_SOURCE_DIR}/include/Device/hfnlDAQ/HfnlWorker.h        # [工作线程] 帧处理：频谱 + 风廓线累积 + 喂图（随卡走）
        # lidarqDAQ：国耀卡。常发流——无启动命令，靠帧号 + 包序重组整帧，故**不设看门狗**。
        ${CMAKE_SOURCE_DIR}/include/Device/lidarqDAQ/LidarQRunSide.h   # 运行侧：协议常量 + LidarQGeometry（两规格预设）+ LidarQCollector
        ${CMAKE_SOURCE_DIR}/include/Device/lidarqDAQ/LidarQDevice.h    # 官邸（makeCollector + onCollected 投帧 + 累积时间直发口 + 值持有处理器）
        ${CMAKE_SOURCE_DIR}/include/Device/lidarqDAQ/LidarQWorker.h    # [工作线程] 帧处理：抽谱（quint16 加宽，不 swap）+ 径向风（物理常量占位待实测）
        # mcztGMB：走 pcap/UDP 的**云台**——正因为它，采集词汇不能挂连接层（见 AcqSaver.h 头注）。
        ${CMAKE_SOURCE_DIR}/include/Device/mcztGMB/McztVocab.h         # 协议实现层：EB90/146F 帧常量 + AxisCmd 位表 + 角速度↔码 + 累加和
        ${CMAKE_SOURCE_DIR}/include/Device/mcztGMB/McztConfig.h        # 型号夹宪法（判到位阈值 / 两档时限 / UI 默认值——量程直读 McztVocab）
        ${CMAKE_SOURCE_DIR}/include/Device/mcztGMB/McztRunSide.h       # 运行侧：两轴 meta + 意图 → 指令（buildFrame / withinTravel / startOf / stopOf）
        ${CMAKE_SOURCE_DIR}/include/Device/mcztGMB/McztDevice.h        # 官邸（make* 规格出口族 + 告警复位/标零直发口 + 常态灶实时角度 + kModel）
        # （Sleep 伪设备整族已退役 [二十四裁]——沉降等待改 SleepAwaiter，住 DeviceCoro.h。）

        # 全局配置
        ${CMAKE_SOURCE_DIR}/include/AppConfig.h
        ${CMAKE_SOURCE_DIR}/include/Widgets/RangeSlider.h

        # 新工作台（2026-09-14）：合集栏 + 通用设备页（含 Q_OBJECT，须经 AUTOMOC）
        ${CMAKE_SOURCE_DIR}/include/Workbench/Workbench.h      # 整个工作台的 C++ 那一半（外壳也 QML 了）
        ${CMAKE_SOURCE_DIR}/qml/qtquickcontrols2.conf          # Quick Controls 的样式与字体（清单里挂一份，改了能看见）
        ${CMAKE_SOURCE_DIR}/include/Workbench/TaskPage.h       # 任务页的 C++ 那一半（值与零件）
        ${CMAKE_SOURCE_DIR}/include/Workbench/BeamCompassItem.h # 波束罗盘（QQuickPaintedItem，QML 里叫 BeamCompass）
        # 设备页右栏的自造件住设备栈（2026-09-14：分区由设备自己做，设备页只摆）
        ${CMAKE_SOURCE_DIR}/include/Device/DeviceBase/PcapNetworkCard.h
        # 图表 widget（DockWidget/ChartWidget 子目录）
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/VTK3DBase.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/Wind2DChart.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/WindBarbChart.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/GMBAngleChart.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/QuickChartItem.h
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/SeriesChart.h   # 折线族（画布之上的一层）
        ${CMAKE_SOURCE_DIR}/include/DockWidget/ChartWidget/ChartThinning.h # 抽稀的公用零件（自由函数，不进基类）

        # RUN（协程库 DeviceCoro 已出栈归 Device/ 根——设备栈的调用面，编排只是消费者）
        ${CMAKE_SOURCE_DIR}/include/RUNManager/RunPlan.h
        ${CMAKE_SOURCE_DIR}/include/RUNManager/AcqTask.h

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

        # RUN（AcqTask 为 header-only，无 .cpp）

        # hfnlDAQ 处理层 / Algorithm（HfnlWorker / HfnlSaver / 五个算法头现为 header-only，无 .cpp）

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

# ============================================================
# QML 模块（2026-09-21，迁 QML 中）
#
# **一个扁平模块 `Lidar`，文件名带型号前缀**（SqafConnection / McztControl…）：QML 模块的类型名
# 是全局的，子目录里的同名文件（两台云台各一份 ConnectionSection.qml）会撞车；用前缀换取
# 「公共件与官邸自己的 QML 互相 import 得到」这件事，比一夹一模块省事得多。
# 官邸那几份由 Loader 按 URL 加载（qrc:/qt/qml/Lidar/qml/XxxYyy.qml），公共件按类型名直接用。
# ============================================================
qt_add_qml_module(LiDAR_DataACQ
        URI Lidar
        VERSION 1.0
        # **前缀写死**：本机 Qt 6.11 的默认前缀是 "/"（文档说的是 /qt/qml），资源会落在
        # :/Lidar/… —— 而引擎默认的 QML 导入路径只含 :/qt/qml，于是 import Lidar 找不到、
        # 按 URL 加载也对不上。别赌默认值，钉死。
        RESOURCE_PREFIX "/qt/qml"
        QML_FILES
        # 公共件
        qml/Section.qml       # 可折叠分区（CollapsibleSection 的对应物）
        qml/ParamRow.qml      # 一个参数一行（addParamRow 的对应物；**参数 QML 契约的唯一事实源**）
        # 输入框族（C++ 参数对象的 QML 替身；契约与判据写在 ValueField.qml 头注）
        qml/FieldRow.qml      # 一行：提示词 + 一个输入框（ParamRow 的摊平版对应物）
        qml/FieldStrip.qml    # 几个框并排一行，提示词在上（ParamStrip 的摊平版对应物）
        qml/ValueField.qml    # 公共壳：两段式校验 + 提交/复原 + text 不绑定
        qml/IntField.qml      # 整数
        qml/RealField.qml     # 实数
        qml/IPv4Field.qml     # IPv4（值是字符串）
        qml/MacField.qml      # MAC（值是字符串）
        qml/ParamStrip.qml    # 几个参数并排一行（controlStrip 的对应物）
        qml/LogSection.qml    # 右栏最后一块：本台设备的日志
        qml/DevicePage.qml    # 一页：左绘图区、右分区栏
        qml/TaskPage.qml      # 采集任务页（**任务页 QML 契约的唯一事实源**写在它的头注）
        qml/SaveSection.qml   # 任务页的「落盘」分区：本地 + 预上传（SFTP）
        qml/Workbench.qml     # 外壳：合集栏 + 页面栈（**外壳契约的唯一事实源**写在它的头注）
        qml/CollectionTab.qml # 合集栏上的一个标签
        # 云台族（两台云台共用的那整块分区「状态与定位」：读数 + 标定 + 两种前往 + 停止）
        qml/GimbalSection.qml
        # 网口设备共用的连接表单（铭辰云台 / 国实卡 / 国耀卡三台）
        qml/PcapCard.qml
        # 视强云台（第一台迁过来的官邸）
        qml/SqafConnection.qml
        qml/SqafControl.qml
        # 铭辰云台（第二台）
        qml/McztConnection.qml
        qml/McztControl.qml
        # ── 绘图区（2026-09-21）：每张图自己怎么摆归各自的 View，官邸只负责摆标签页 ──
        qml/ChartHolder.qml    # 把 C++ 造的绘图 item 挂进场景（只换 parent，不归 QML 删）
        qml/ChartTabs.qml      # 几张图进标签页（标题在这儿给——图表不再是控件，没有 windowTitle 了）
        qml/AngleChartView.qml # 云台角度时间窗（无控件条）
        qml/Spec3DView.qml     # 3D 功率谱（VTK 画布 + 控件条；主题与可见性也由它推给 C++）
        qml/Wind2DView.qml     # 风速 | CNR 剖面
        qml/BarbView.qml       # 风羽图
        qml/GimbalCharts.qml   # 云台族的绘图区（就一张）
        # 两张采集卡
        qml/DirPicker.qml      # 保存目录（DirectoryPicker.h 的对应物）
        qml/HfnlConnection.qml
        qml/HfnlControl.qml
        qml/HfnlCharts.qml
        qml/LidarQConnection.qml
        qml/LidarQControl.qml
        qml/LidarQCharts.qml
)

# Quick Controls 的样式与字体：Qt 按 :/qtquickcontrols2.conf 这个固定名字找，故改名摆到资源根。
# **控件字体非在这儿设不可**——它来自样式（QQuickTheme）而不是 QGuiApplication::font，见那个文件的头注。
set_source_files_properties(qml/qtquickcontrols2.conf PROPERTIES QT_RESOURCE_ALIAS qtquickcontrols2.conf)
qt_add_resources(LiDAR_DataACQ "controls_conf" PREFIX "/" FILES qml/qtquickcontrols2.conf)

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
        # **QML_ELEMENT 要的**：qt_add_qml_module 生成的注册文件按**裸文件名** `#include <X.h>`
        # 找声明类型的那个头（见 build/lidar_dataacq_qmltyperegistrations.cpp），找不到就只留一行
        # 的 __has_include 假分支、编译期报"未声明的标识符"。BeamCompassItem.h 住这儿。
        ${CMAKE_SOURCE_DIR}/include/Workbench
)

target_link_libraries(LiDAR_DataACQ PRIVATE
        Qt6::Widgets
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::QuickDialogs2
        Qt6::QuickWidgets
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
# 2026-09-25 实际踩到一次：Python 被 IObit 误卸载，缓存里成了 _Python3_EXECUTABLE-NOTFOUND，
# 只因 CMake 一直没重跑才没暴露；一改 CMakeLists 触发重配置就炸。Python 后来装回来了，
# 但这行仍按 QUIET 留着——**附属工具不该对主程序有否决权**，下次再被误卸也不该是这个后果。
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
