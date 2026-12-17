cmake_minimum_required(VERSION 3.28)
project(LidarBoardWorkbench LANGUAGES CXX)

find_package(Qt6 6.8.3 REQUIRED COMPONENTS Core)
include(FetchContent)
set(HANDLECORE_WITH_PCAP ON)
include(../../cmake/HandleDependency.cmake)
include(../../cmake/ModuleDependencies.cmake)
FetchContent_MakeAvailable(lidar_algorithm lidar_devicecore)

include(../../cmake/LocalResidenceSources.cmake)
lidar_default_residence_source(LIDAR_MCZT_SOURCE DEVICE McztDevice)
lidar_default_residence_source(LIDAR_CDL5_SOURCE DEVICE cdl5Device)
lidar_default_residence_source(LIDAR_FIXEDTASK_SOURCE TASK FixedTask)
lidar_default_residence_source(LIDAR_CYCLETASK_SOURCE TASK CycleTask)
lidar_default_residence_source(LIDAR_SNAKETASK_SOURCE TASK SnakeTask)
foreach(module FAMILYCORE MCZT CDL5 FIXEDTASK CYCLETASK SNAKETASK RAPIDJSON DMA_PROXY CDL5_CTRL)
    set(LIDAR_${module}_SOURCE "" CACHE PATH "${module} source checkout")
    if(NOT IS_DIRECTORY "${LIDAR_${module}_SOURCE}")
        message(FATAL_ERROR "Set LIDAR_${module}_SOURCE to its source directory")
    endif()
endforeach()
add_subdirectory("${LIDAR_FAMILYCORE_SOURCE}/optional/pcap-forms" pcap-forms)

set(task_base "${LIDAR_FAMILYCORE_SOURCE}/optional/task-support/include")
set(workbench_sources main.cpp Cdl5RawDevice.h
    "${LIDAR_MCZT_SOURCE}/include/McztDevice.h"
    "${LIDAR_CDL5_SOURCE}/include/AcquisitionHandle.h"
    "${task_base}/TaskBase.h"
    "${LIDAR_FIXEDTASK_SOURCE}/include/FixedTask.h"
    "${LIDAR_CYCLETASK_SOURCE}/include/CycleTask.h"
    "${LIDAR_SNAKETASK_SOURCE}/include/SnakeTask.h")
function(configure_workbench target)
add_executable(${target} ${workbench_sources})
set_target_properties(${target} PROPERTIES AUTOMOC ON)
target_include_directories(${target} PRIVATE
    "${LIDAR_FAMILYCORE_SOURCE}/include" "${LIDAR_MCZT_SOURCE}/include"
    "${LIDAR_CDL5_SOURCE}/include" "${LIDAR_DMA_PROXY_SOURCE}" "${LIDAR_CDL5_CTRL_SOURCE}"
    "${LIDAR_FIXEDTASK_SOURCE}/include" "${LIDAR_CYCLETASK_SOURCE}/include"
    "${LIDAR_SNAKETASK_SOURCE}/include" "${task_base}")
if(NOT EXISTS "${LIDAR_FAMILYCORE_SOURCE}/include/DAQFamily/WindProfileFrame.h")
    set(LIDAR_CHARTCORE_SOURCE "" CACHE PATH "ChartCore checkout for legacy FamilyCore pins")
    if(NOT EXISTS "${LIDAR_CHARTCORE_SOURCE}/include/DataArrays.h")
        message(FATAL_ERROR "This FamilyCore source requires LIDAR_CHARTCORE_SOURCE with DataArrays.h")
    endif()
    target_include_directories(${target} PRIVATE "${LIDAR_CHARTCORE_SOURCE}/include")
endif()
target_include_directories(${target} SYSTEM PRIVATE "${LIDAR_RAPIDJSON_SOURCE}/include")
target_link_libraries(${target} PRIVATE Lidar::DeviceCore Lidar::Algorithm Lidar::PcapForms)
target_link_options(${target} PRIVATE "LINKER:--enable-new-dtags")

endfunction()

set(LIDAR_UICORE_NATIVE_SOURCE "" CACHE PATH "Local UICore repository")
if(NOT EXISTS "${LIDAR_UICORE_NATIVE_SOURCE}/http/native/CMakeLists.txt")
    message(FATAL_ERROR "Native Workbench requires LIDAR_UICORE_NATIVE_SOURCE with native WSCore")
endif()
add_subdirectory(native)
configure_workbench(lidar-workbench-native)
target_link_libraries(lidar-workbench-native PRIVATE lidar_native_workbench_model)
