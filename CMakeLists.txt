cmake_minimum_required(VERSION 3.28)
project(LiDAR_DataACQ VERSION 1.1.3 LANGUAGES CXX)
# 唯一版本源：Windows 资源、程序版本和发布工具都从这里派生。
set(LIDAR_VERSION_SUFFIX "-sim")
set(LIDAR_VERSION_STRING "${PROJECT_VERSION}${LIDAR_VERSION_SUFFIX}")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "请使用独立构建目录，例如 cmake -S . -B build")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

# 由调用方通过 CMAKE_PREFIX_PATH / Qt6_ROOT 选择同一套 Qt；不绑定本机安装路径。
# Surface 使用 QRhi 私有 API，验证基线为 Qt 6.11.2。
find_package(Qt6 6.11 REQUIRED COMPONENTS Gui Qml Quick GuiPrivate ShaderTools)
find_package(OpenMP REQUIRED COMPONENTS CXX)

# 目录即清单：本分支仅保留虚拟型号，所有生产头与 QML 都参与构建和元对象登记。
file(GLOB_RECURSE LIDAR_HEADERS CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/include/*.h")
file(GLOB_RECURSE LIDAR_QML_FILES CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/include/*.qml" "${CMAKE_SOURCE_DIR}/include/*.js")
qt_add_executable(LiDAR_DataACQ MANUAL_FINALIZATION ${LIDAR_HEADERS} src/main.cpp)
if(WIN32)
    configure_file(src/version.rc.in "${CMAKE_BINARY_DIR}/version.rc" @ONLY)
    target_sources(LiDAR_DataACQ PRIVATE src/LiDAR_DataACQ.rc "${CMAKE_BINARY_DIR}/version.rc")
endif()

# 单一 QML 模块，资源地址压平；官邸拥有后端，公共页面只排列原生页面与分区实例。
foreach(_qml IN LISTS LIDAR_QML_FILES)
    get_filename_component(_name "${_qml}" NAME)
    set_source_files_properties("${_qml}" PROPERTIES QT_RESOURCE_ALIAS "${_name}")
endforeach()
set_source_files_properties(include/UI/Controls/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(LiDAR_DataACQ URI Lidar VERSION 1.0 RESOURCE_PREFIX "/qt/qml" QML_FILES ${LIDAR_QML_FILES})

# Fluent 控件在两端保持一致，Linux 使用可安装的黑体族；不依赖 Windows 字体。
if(WIN32)
    set(LIDAR_FONT_FAMILY "Microsoft YaHei UI")
else()
    set(LIDAR_FONT_FAMILY "Noto Sans CJK SC")
endif()
configure_file(include/UI/Controls/qtquickcontrols2.conf.in "${CMAKE_CURRENT_BINARY_DIR}/qtquickcontrols2.conf" @ONLY)
qt_add_resources(LiDAR_DataACQ controls_conf PREFIX / BASE "${CMAKE_CURRENT_BINARY_DIR}"
    FILES "${CMAKE_CURRENT_BINARY_DIR}/qtquickcontrols2.conf")
set_source_files_properties(config/simulation.example.json PROPERTIES QT_RESOURCE_ALIAS simulation.example.json)
qt_add_resources(LiDAR_DataACQ simulation_defaults PREFIX / FILES config/simulation.example.json)
qt_add_shaders(LiDAR_DataACQ surface_shaders PREFIX /shaders BASE include/UI/Chart/Surface/shaders
    FILES include/UI/Chart/Surface/shaders/surface.vert include/UI/Chart/Surface/shaders/surface.frag)

target_compile_definitions(LiDAR_DataACQ PRIVATE QT_NO_KEYWORDS
    LIDAR_VERSION_STRING="${LIDAR_VERSION_STRING}" LIDAR_FONT_FAMILY="${LIDAR_FONT_FAMILY}")
if(MSVC)
    target_compile_definitions(LiDAR_DataACQ PRIVATE NOMINMAX)
    target_compile_options(LiDAR_DataACQ PRIVATE /W4)
    # 只对 Qt 生成的缓存关闭优化阶段的模板不可达警告，不影响手写源码。
    get_target_property(_lidar_sources LiDAR_DataACQ SOURCES)
    foreach(_src IN LISTS _lidar_sources)
        if(_src MATCHES "/[.]rcc/qmlcache/")
            set_source_files_properties("${_src}" PROPERTIES COMPILE_OPTIONS "/wd4702")
        endif()
    endforeach()
else()
    target_compile_options(LiDAR_DataACQ PRIVATE -Wall -Wextra -Wpedantic)
endif()
# QML 类型登记生成的代码按头文件名包含声明，因此各类型所在目录需在搜索路径中。
target_include_directories(LiDAR_DataACQ PRIVATE
    include include/Device include/Device/Base include/Device/Handle
    include/Device/GMB/Sim include/Device/DAQ/Sim
    include/Task include/Simulation include/Algorithm/Geometry include/Algorithm/Wind
    include/UI/Chart include/UI/Chart/Base include/UI/Chart/Surface)
target_link_libraries(LiDAR_DataACQ PRIVATE Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick OpenMP::OpenMP_CXX)
qt_finalize_executable(LiDAR_DataACQ)

# Windows 开发启动器：只补当前 Qt 的运行库路径，保留调用者工作目录和参数。
if(WIN32)
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/run_LiDAR_DataACQ.cmd"
        CONTENT "@echo off\r\nset \"PATH=$<TARGET_FILE_DIR:Qt6::Core>;%PATH%\"\r\n\"$<TARGET_FILE:LiDAR_DataACQ>\" %*\r\n"
        CONDITION $<CONFIG:Release>)
endif()
