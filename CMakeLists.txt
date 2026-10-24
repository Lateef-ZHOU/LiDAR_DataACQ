cmake_minimum_required(VERSION 3.16)
project(LiDAR_DataACQ VERSION 1.1.2 LANGUAGES CXX)
# 版本号只写这一处（2026-10-15 用户定）：主 = 架构（Handle 基 / Device 基 / 设备族 / 协程任务编排）与对外数据格式、接口，
# 架构不重设计就不变；次 = 架构之上的功能；修 = 优化与小更新。变体分支只改下一行的后缀（如 "-sim"），全量版留空。
# exe 的版本资源（src/version.rc.in → build/version.rc）、applicationVersion（窗口标题经 Qt.application.version 读）、
# 打包与发版脚本（从 exe 的版本资源取号）都由此派生；tag 必须等于 "v${LIDAR_VERSION_STRING}"，scripts/release.ps1 核对。
set(LIDAR_VERSION_SUFFIX "-sim") # 保留 UI 的数字样机精简版
set(LIDAR_VERSION_STRING "${PROJECT_VERSION}${LIDAR_VERSION_SUFFIX}")
configure_file(src/version.rc.in "${CMAKE_BINARY_DIR}/version.rc" @ONLY)

# ============================================================
# ① 工程与工具链
# ============================================================
# 禁止内部构建：在 build/ 之类的外部目录里配置（mkdir build && cd build && cmake ..）。
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "内部构建(in-source build)不被允许，请使用外部构建目录（例如 build/）")
endif ()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# 全仓纯头实现，Q_OBJECT 都在头里：头列进目标源（见 ③），AUTOMOC 才会给它们生成 moc。
set(CMAKE_AUTOMOC ON)

# **只按 MSVC 构建**（用户定）：本机只有 msvc2022_64 这一套 Qt，警告政策、资源脚本等也只按 MSVC 写；
# 别的编译器没遇到，不预留分支。
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    message(FATAL_ERROR "本工程只按 MSVC 构建，当前编译器: ${CMAKE_CXX_COMPILER_ID}")
endif()

set(CMAKE_PREFIX_PATH
        "C:/CPPLibrary/Qt/6.11.2/msvc2022_64"
        "C:/CPPLibrary/NPCap"
        "C:/CPPLibrary/libserialport"
)

# ============================================================
# ② 依赖
# ============================================================
# 只列 C++ 直接用到的模块。QML 里 import 的 QtQuick.Controls 是引擎按导入路径在运行时装的插件，
# 与链接无关（Qt 是动态库），样式名由 UI/Controls/qtquickcontrols2.conf 定，C++ 不碰 QQuickStyle。
find_package(Qt6 REQUIRED COMPONENTS
        Gui
        Qml
        Quick
        GuiPrivate
        ShaderTools
)
# libserialport：同步阻塞串口 I/O，不用 Qt6::SerialPort；安装自带 CMake 包，imported target 携带头 / 库 / 配置映射
find_package(libserialport REQUIRED)
find_package(NPCap REQUIRED)
# OpenMP：径向风和风廓线算法使用；Collector 的逐包解析保持串行。
find_package(OpenMP REQUIRED)

# ============================================================
# ③ 目标与清单
# ============================================================
# **目录即清单**（用户定）：include/ 下每个 .h 都归本目标、每份 .qml/.js 都归模块 Lidar，没有例外，故按目录收，
# 加文件 = 放进对的夹（CONFIGURE_DEPENDS：每次构建先重扫一遍，几十个文件可忽略）。每个文件是什么写在它自己的头注里。
#   include/
#     Algorithm/  Geometry/（LinAlg ← SO3 ← 云台位形模型 / 站点标定）  Wind/（谱 → 径向风 → 风廓线；风 → 几何单向）
#     Device/     Base/（机制与契约）← Handle/（两条连接机制）← GMB/、DAQ/（族层；型号夹住各自族夹之下）；QMLDeviceHub.qml（QML 装配根）
#     Task/       任务族基、三个独立编排、计划输入与预览
#     UI/         公共控件、绘图与页面布局
#       Controls/ 基础输入、收缩分区、布局与主题，供业务页面复用
#       Chart/    Base/（2D 自绘底座）  Surface/（QRhi 3D 功率谱）及公共绘图装配
#       Page/ ModulePage / TabPane、侧栏和日志，供业务页面继承
#       Workbench/ 工作台标签与模块页面摆放
#   src/          可执行文件自己的三件：入口、Windows 资源脚本、图标
file(GLOB_RECURSE LIDAR_HEADERS CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/include/*.h")
file(GLOB_RECURSE LIDAR_QML_FILES CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/include/*.qml" "${CMAKE_SOURCE_DIR}/include/*.js")

qt_add_executable(LiDAR_DataACQ MANUAL_FINALIZATION
        ${LIDAR_HEADERS}
        src/main.cpp         # 入口：图形后端 / 样式 / 字体三件前置，然后造工作台；全仓没有别的 .cpp
        src/LiDAR_DataACQ.rc # Windows 资源脚本：把同夹的 LiDAR_DataACQ.ico 以 IDI_ICON1 嵌进 exe（资源管理器与窗口类都按它取图标）
        "${CMAKE_BINARY_DIR}/version.rc" # 版本资源：由 src/version.rc.in 按 project(VERSION) 生成，exe 属性页与打包脚本读它
        include/UI/Controls/qtquickcontrols2.conf # 样式文件挂进清单，IDE 里改了能看见；真正的打包在下面 qt_add_resources
)

# ── QML 模块 Lidar ──
# QML 随职责放置：业务分区与计划留在 Device/Task，公共控件与图表位于 UI，公共页面归 UI/Page，主窗口归 UI/Workbench。
# 单一模块保持资源地址稳定；目录表达依赖边界，业务组件只使用公共基础 UI，不引用工作台装配组件。
# **一个扁平模块，文件名带型号前缀**（SqafConnection / McztControl…）：QML 模块的类型名是全局的，同名会撞车；
# 用前缀换取「公共件与官邸自己的 QML 互相 import 得到」这件事，比一夹一模块省事得多。
# **资源路径压平**：给每份 .qml 设别名 = 裸文件名，于是不管源码住哪个夹，资源里都在 qrc:/qt/qml/Lidar/ 这一层——
# 官邸直接声明图窗与分区实例，公共页只摆放；公共件按类型名使用，叶子壳（IntField 用
# ValueField 之类）靠同目录隐式导入、不必 import Lidar。
foreach(_qml IN LISTS LIDAR_QML_FILES)
    get_filename_component(_name "${_qml}" NAME)
    set_source_files_properties("${_qml}" PROPERTIES QT_RESOURCE_ALIAS "${_name}")
endforeach()
# 清单里唯一一条按文件写的属性：Theme 是单例（文件里有 pragma Singleton，qmldir 也得这么登记）。
set_source_files_properties(include/UI/Controls/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(LiDAR_DataACQ
        URI Lidar
        VERSION 1.0
        # **前缀写死**：本机 Qt 6.11 的默认前缀是 "/"（文档说的是 /qt/qml），资源会落在 :/Lidar/…——而引擎默认的
        # QML 导入路径只含 :/qt/qml，于是 import Lidar 找不到、按 URL 加载也对不上。别赌默认值，钉死。
        RESOURCE_PREFIX "/qt/qml"
        QML_FILES ${LIDAR_QML_FILES}
)

# ── Quick Controls 的样式与字体 ──
# Qt 按 :/qtquickcontrols2.conf 这个固定名字找，故改名摆到资源根。
# **控件字体非在这儿设不可**——它来自样式（QQuickTheme）而不是 QGuiApplication::font，见那个文件的头注。
set_source_files_properties(include/UI/Controls/qtquickcontrols2.conf PROPERTIES QT_RESOURCE_ALIAS qtquickcontrols2.conf)
qt_add_resources(LiDAR_DataACQ "controls_conf" PREFIX "/" FILES include/UI/Controls/qtquickcontrols2.conf)

# 首次启动生成可编辑配置；运行配置与任务请求不嵌入可执行文件。
set_source_files_properties(config/simulation.example.json PROPERTIES QT_RESOURCE_ALIAS simulation.example.json)
qt_add_resources(LiDAR_DataACQ simulation_defaults PREFIX / FILES config/simulation.example.json)

# 主程序与独立原型共享高度面着色器，窗口统一使用 Direct3D11。
qt_add_shaders(LiDAR_DataACQ surface_shaders PREFIX /shaders BASE include/UI/Chart/Surface/shaders
        FILES include/UI/Chart/Surface/shaders/surface.vert include/UI/Chart/Surface/shaders/surface.frag)

# ============================================================
# ④ 编译政策
# ============================================================
# NOMINMAX：阻止 Windows 头定义 min/max 宏（否则与 std::min / std::max 及同名成员冲突）。
# QT_NO_KEYWORDS：不让 Qt 把 emit / signals / slots / foreach / forever 定义成宏。这几个都是**小写的普通单词**，
#   被定义成宏之后谁拿它当名字谁倒霉——一个回调形参起名 emit，它是空宏，形参名和那次调用一起被预处理器吃掉，
#   编得过、不报警、整张风羽图一根不画。关掉之后那类名字就是普通标识符；本仓库一律写 Q_EMIT / Q_SIGNALS / Q_SLOTS。
target_compile_definitions(LiDAR_DataACQ PRIVATE
        NOMINMAX
        QT_NO_KEYWORDS
        LIDAR_VERSION_STRING="${LIDAR_VERSION_STRING}" # 版本字符串 → applicationVersion（main.cpp），窗口标题经 Qt.application.version 读
)

# /W4：本工程自己的代码以它为准，保持零警告（用户定）。**非写不可**——CMake 3.15 起不再替 MSVC 默认加 /W3，
#   不写就是编译器自己的缺省 /W1，「截断 / 可能丢数据」那几类（C4244 / C4305 …）要 /W2 以上才报。
#   库头（Qt / pcap / libserialport）是 /external:I + /external:W0，不归这一行管：它们自己的警告照旧不出声。
#   moc / qrc / 类型注册这几份生成代码归这一行管（零警告）；qmlcache 那批另见下面。
#   -utf-8 与 -Zc:__cplusplus 不在这儿写：Qt6::Platform 已给 MSVC 注入这两项（连同 -permissive-），见 Qt6Targets.cmake。
target_compile_options(LiDAR_DataACQ PRIVATE /W4)
# qmlcachegen 由 .qml 生成的 C++ 不是我们写的：其中一份（RangeSliderField）会让 Qt 头里的模板在**优化阶段**报
# C4702「无法访问的代码」（`if constexpr … return` 之后的那几行）。这是后端警告，/external:W0 管不住它（微软文档里
# 明写的限制），故只对这批生成文件关掉这一条；我们自己的翻译单元不受影响。
get_target_property(_lidar_sources LiDAR_DataACQ SOURCES)
foreach(_src IN LISTS _lidar_sources)
    if(_src MATCHES "/[.]rcc/qmlcache/")
        set_source_files_properties("${_src}" PROPERTIES COMPILE_OPTIONS "/wd4702")
    endif()
endforeach()

target_include_directories(LiDAR_DataACQ PRIVATE
        "${CMAKE_SOURCE_DIR}/include/Device/Handle"
        "${CMAKE_SOURCE_DIR}/include/Device/GMB/Sqaf"
        "${CMAKE_SOURCE_DIR}/include/Device/GMB/Mczt"
        "${CMAKE_SOURCE_DIR}/include/Device/GMB/Sim"
        "${CMAKE_SOURCE_DIR}/include/Device/DAQ/Hfnl"
        "${CMAKE_SOURCE_DIR}/include/Device/DAQ/LidarQ"
        "${CMAKE_SOURCE_DIR}/include/Device/DAQ/Sim"

        "${CMAKE_SOURCE_DIR}/include/UI/Chart"
        "${CMAKE_SOURCE_DIR}/include/UI/Chart/Base"
        "${CMAKE_SOURCE_DIR}/include/UI/Chart/Surface"
        ${CMAKE_SOURCE_DIR}/include
        # **QML_ELEMENT 要的**：qt_add_qml_module 生成的注册文件按**裸文件名** `#include <X.h>` 找声明类型的那个头
        # （见 build/lidar_dataacq_qmltyperegistrations.cpp），找不到就只留一行的 __has_include 假分支、编译期报
        # "未声明的标识符"。BeamCompassItem.h 住这儿。
        ${CMAKE_SOURCE_DIR}/include/Simulation
        ${CMAKE_SOURCE_DIR}/include/Task
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Geometry
        ${CMAKE_SOURCE_DIR}/include/Algorithm/Wind
        ${CMAKE_SOURCE_DIR}/include/Device
        ${CMAKE_SOURCE_DIR}/include/Device/Base
)

# ============================================================
# ⑤ 链接与收尾
# ============================================================
target_link_libraries(LiDAR_DataACQ PRIVATE
        Qt6::Gui
        Qt6::GuiPrivate
        Qt6::Qml
        Qt6::Quick
        NPCap::wpcap
        NPCap::Packet
        libserialport::libserialport
        OpenMP::OpenMP_CXX
)
qt_finalize_executable(LiDAR_DataACQ)

# ============================================================
# ⑥ 启动脚本：补齐依赖 PATH，保留当前目录并转交命令行参数，同步等待程序退出
# ============================================================
set(DLL_PATHS "")
foreach(prefix ${CMAKE_PREFIX_PATH})
    if(EXISTS "${prefix}/bin")
        string(REPLACE "/" "\\" win_prefix "${prefix}")
        set(DLL_PATHS "${win_prefix}\\bin;${DLL_PATHS}")
    endif()
endforeach()
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/run_LiDAR_DataACQ.cmd"
     CONTENT "@echo off\r\nset \"PATH=${DLL_PATHS}%PATH%\"\r\n\"$<TARGET_FILE:LiDAR_DataACQ>\" %*\r\n"
     CONDITION $<CONFIG:Release>
)
