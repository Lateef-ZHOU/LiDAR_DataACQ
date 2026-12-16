cmake_minimum_required(VERSION 3.28)
project(LidarGimbal LANGUAGES CXX)

find_package(Qt6 6.8.3 REQUIRED COMPONENTS Core)
include(FetchContent)
set(HANDLECORE_WITH_SERIAL OFF)
set(HANDLECORE_WITH_PCAP ON)
include(../../cmake/HandleDependency.cmake)
include(../../cmake/ModuleDependencies.cmake)
FetchContent_MakeAvailable(lidar_algorithm lidar_devicecore)

include(../../cmake/LocalResidenceSources.cmake)
lidar_default_residence_source(LIDAR_MCZT_SOURCE DEVICE McztDevice)
if(NOT LIDAR_MCZT_SOURCE OR NOT LIDAR_FAMILYCORE_SOURCE)
    message(FATAL_ERROR "Set LIDAR_MCZT_SOURCE and LIDAR_FAMILYCORE_SOURCE to the matching source checkouts")
endif()
add_subdirectory("${LIDAR_FAMILYCORE_SOURCE}/optional/pcap-forms" pcap-forms)

add_executable(lidar-gimbal main.cpp "${LIDAR_MCZT_SOURCE}/include/McztDevice.h")
set_target_properties(lidar-gimbal PROPERTIES AUTOMOC ON)
target_include_directories(lidar-gimbal PRIVATE
    "${LIDAR_MCZT_SOURCE}/include"
    "${LIDAR_FAMILYCORE_SOURCE}/include")
target_link_libraries(lidar-gimbal PRIVATE Lidar::DeviceCore Lidar::Algorithm Lidar::PcapForms)
target_link_options(lidar-gimbal PRIVATE "LINKER:--enable-new-dtags")
