cmake_minimum_required(VERSION 3.28)
project(SimSurfaceProbe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(CMAKE_PREFIX_PATH "C:/CPPLibrary/Qt/6.11.2/msvc2022_64"
    "C:/CPPLibrary/NPCap" "C:/CPPLibrary/libserialport")
find_package(Qt6 REQUIRED COMPONENTS Quick GuiPrivate ShaderTools Test)
find_package(libserialport REQUIRED)
find_package(OpenMP REQUIRED)
set(HANDLECORE_WITH_SERIAL ON)
set(HANDLECORE_WITH_PCAP ON)
set(HANDLECORE_WITH_SIM_GIMBAL ON)
set(HANDLECORE_WITH_SIM_CARD ON)
include("${REPO}/cmake/HandleDependency.cmake")
set(TASKCORE_WITH_QML ON)
include("${REPO}/cmake/CoreModules.cmake")
include("${REPO}/cmake/UIModules.cmake")
qt_standard_project_setup(REQUIRES 6.11)
file(GLOB_RECURSE HEADERS "${REPO}/include/*.h")
file(GLOB_RECURSE VIEWS "${REPO}/include/*.qml" "${REPO}/include/*.js")
foreach(view IN LISTS VIEWS)
    get_filename_component(name "${view}" NAME)
    set_source_files_properties("${view}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qt_add_executable(sim_surface_probe probe.cpp ${HEADERS})
lidar_link_ui(sim_surface_probe)
qt_add_qml_module(sim_surface_probe URI Lidar VERSION 1.0 RESOURCE_PREFIX /qt/qml DEPENDENCIES Lidar.UI Lidar.Charts Lidar.TaskUI
        IMPORT_PATH ${LIDAR_QML_IMPORT_PATHS} NO_CACHEGEN QML_FILES Probe.qml ProbeHfnlCharts.qml ProbeLidarQCharts.qml ProbeSimCardCharts.qml ${VIEWS})
qt_add_resources(sim_surface_probe controls PREFIX / BASE "${REPO}/src"
    FILES "${REPO}/src/qtquickcontrols2.conf")
target_include_directories(sim_surface_probe PRIVATE
        "${REPO}/include/Device/Handle"
        "${REPO}/include/Device/GMB/Sqaf"
        "${REPO}/include/Device/GMB/Mczt"
        "${REPO}/include/Device/GMB/Sim"
        "${REPO}/include/Device/DAQ/Hfnl"
        "${REPO}/include/Device/DAQ/LidarQ"
        "${REPO}/include/Device/DAQ/Sim"
 "${REPO}/include" "${REPO}/include/Task"
 "${REPO}/include/Task/Fixed" "${REPO}/include/Task/Cycle" "${REPO}/include/Task/Snake"


    "${REPO}/include/Device"

      )
target_compile_definitions(sim_surface_probe PRIVATE QT_NO_KEYWORDS NOMINMAX)
target_compile_options(sim_surface_probe PRIVATE /W4 /utf-8 /external:W0 /MP4)
target_link_libraries(sim_surface_probe PRIVATE Lidar::TaskCore Lidar::Serial Qt6::Quick Qt6::GuiPrivate Qt6::Test
    Lidar::Pcap Lidar::SimGimbal Lidar::SimCard OpenMP::OpenMP_CXX)
