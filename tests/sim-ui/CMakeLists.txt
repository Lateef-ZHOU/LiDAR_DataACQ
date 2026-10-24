cmake_minimum_required(VERSION 3.28)
project(SimUiProbe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(CMAKE_PREFIX_PATH "C:/CPPLibrary/Qt/6.11.2/msvc2022_64"
    "C:/CPPLibrary/NPCap" "C:/CPPLibrary/libserialport")
find_package(Qt6 REQUIRED COMPONENTS Quick GuiPrivate ShaderTools Test)
find_package(libserialport REQUIRED)
find_package(NPCap REQUIRED)
find_package(OpenMP REQUIRED)
qt_standard_project_setup(REQUIRES 6.11)
file(GLOB_RECURSE HEADERS "${REPO}/include/*.h")
file(GLOB_RECURSE VIEWS "${REPO}/include/*.qml" "${REPO}/include/*.js")
foreach(view IN LISTS VIEWS)
    get_filename_component(name "${view}" NAME)
    set_source_files_properties("${view}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
set_source_files_properties("${REPO}/include/UI/Controls/Theme.qml" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_executable(sim_ui_probe probe.cpp ${HEADERS})
qt_add_qml_module(sim_ui_probe URI Lidar VERSION 1.0 RESOURCE_PREFIX /qt/qml NO_CACHEGEN QML_FILES ${VIEWS})
qt_add_resources(sim_ui_probe controls PREFIX / BASE "${REPO}/include/UI/Controls"
    FILES "${REPO}/include/UI/Controls/qtquickcontrols2.conf")
qt_add_shaders(sim_ui_probe shaders PREFIX /shaders BASE "${REPO}/include/UI/Chart/Surface/shaders"
    FILES "${REPO}/include/UI/Chart/Surface/shaders/surface.vert" "${REPO}/include/UI/Chart/Surface/shaders/surface.frag")
target_include_directories(sim_ui_probe PRIVATE
        "${REPO}/include/Device/Handle"
        "${REPO}/include/Device/GMB/Sqaf"
        "${REPO}/include/Device/GMB/Mczt"
        "${REPO}/include/Device/GMB/Sim"
        "${REPO}/include/Device/DAQ/Hfnl"
        "${REPO}/include/Device/DAQ/LidarQ"
        "${REPO}/include/Device/DAQ/Sim"
 "${REPO}/include" "${REPO}/include/Task" "${REPO}/include/Simulation"
    "${REPO}/include/Algorithm/Geometry"
    "${REPO}/include/Algorithm/Wind"
    "${REPO}/include/Device"
    "${REPO}/include/Device/Base"
    "${REPO}/include/UI/Chart" "${REPO}/include/UI/Chart/Base" "${REPO}/include/UI/Chart/Surface")
target_compile_definitions(sim_ui_probe PRIVATE QT_NO_KEYWORDS NOMINMAX)
target_compile_options(sim_ui_probe PRIVATE /W4 /utf-8 /external:W0 /MP4)
target_link_libraries(sim_ui_probe PRIVATE Qt6::Quick Qt6::GuiPrivate Qt6::Test
    libserialport::libserialport NPCap::wpcap NPCap::Packet OpenMP::OpenMP_CXX)

qt_add_resources(sim_ui_probe simulation_defaults PREFIX / BASE "${REPO}/config" FILES "${REPO}/config/simulation.example.json")
