include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/ResidenceDependencies.cmake")

FetchContent_MakeAvailable(lidar_mcztdevice lidar_fixedtask lidar_cycletask lidar_snaketask)
set(TCM232_WITH_SERIAL ${HANDLECORE_WITH_SERIAL})
set(RAYSHINING_WITH_SERIAL ${HANDLECORE_WITH_SERIAL})
FetchContent_MakeAvailable(lidar_tcm232device lidar_rayshiningdevice)
set(CDL5_WITH_DEVICE ON)
set(CDL5_WITH_DMA OFF)
FetchContent_MakeAvailable(lidar_cdl5device)

set(LIDAR_RESIDENCE_TARGETS
    Lidar::McztDevice Lidar::Cdl5Device Lidar::Tcm232Qml Lidar::RayshiningDevice
    Lidar::FixedTask Lidar::CycleTask Lidar::SnakeTask)
set(LIDAR_RESIDENCE_URIS
    Lidar.Mczt Lidar.Cdl5 Lidar.Tcm232 Lidar.Rayshining Lidar.FixedTask Lidar.CycleTask Lidar.SnakeTask)
set(LIDAR_RESIDENCE_PLUGINS
    LidarMcztDeviceplugin LidarCdl5Deviceplugin Tcm232Typesplugin RayshiningDeviceplugin
    LidarFixedTaskplugin LidarCycleTaskplugin LidarSnakeTaskplugin)

if(LIDAR_WITH_ALL_RESIDENCES)
    FetchContent_MakeAvailable(lidar_sqafdevice lidar_hfnldevice lidar_lidarqdevice lidar_simgimbaldevice lidar_simcarddevice)
    list(APPEND LIDAR_RESIDENCE_TARGETS
        Lidar::SqafDevice Lidar::HfnlDevice Lidar::LidarQDevice Lidar::SimGimbalDevice Lidar::SimCardDevice)
    list(APPEND LIDAR_RESIDENCE_URIS Lidar.Sqaf Lidar.Hfnl Lidar.LidarQ Lidar.SimGimbal Lidar.SimCard)
    list(APPEND LIDAR_RESIDENCE_PLUGINS
        LidarSqafDeviceplugin LidarHfnlDeviceplugin LidarLidarQDeviceplugin LidarSimGimbalDeviceplugin LidarSimCardDeviceplugin)
endif()

foreach(module IN LISTS LIDAR_RESIDENCE_TARGETS)
    get_target_property(output "${module}" QT_QML_MODULE_OUTPUT_DIRECTORY)
    get_filename_component(import_root "${output}/../.." ABSOLUTE)
    list(APPEND LIDAR_QML_IMPORT_PATHS "${import_root}")
endforeach()

function(lidar_link_residences target)
    target_link_libraries(${target} PRIVATE ${LIDAR_RESIDENCE_TARGETS} ${LIDAR_RESIDENCE_PLUGINS})
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ImportResidences.cpp")
    if(LIDAR_WITH_ALL_RESIDENCES)
        target_compile_definitions(${target} PRIVATE LIDAR_WITH_ALL_RESIDENCES)
    endif()
endfunction()
