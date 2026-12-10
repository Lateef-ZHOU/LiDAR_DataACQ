cmake_minimum_required(VERSION 3.28)
project(LidarGimbal LANGUAGES CXX)

find_package(Qt6 6.8.3 REQUIRED COMPONENTS Core)
find_path(PCAP_INCLUDE_DIR NAMES pcap/pcap.h REQUIRED)
find_library(PCAP_LIBRARY NAMES pcap REQUIRED)

foreach(module MCZT HANDLECORE FAMILYCORE ALGORITHM)
    set(LIDAR_${module}_SOURCE "" CACHE PATH "${module} source checkout")
    if(NOT IS_DIRECTORY "${LIDAR_${module}_SOURCE}/include")
        message(FATAL_ERROR "Set LIDAR_${module}_SOURCE to the pinned source checkout")
    endif()
endforeach()

add_executable(lidar-gimbal main.cpp)
target_compile_features(lidar-gimbal PRIVATE cxx_std_20)
target_include_directories(lidar-gimbal PRIVATE
    "${PCAP_INCLUDE_DIR}"
    "${LIDAR_MCZT_SOURCE}/include"
    "${LIDAR_HANDLECORE_SOURCE}/include"
    "${LIDAR_FAMILYCORE_SOURCE}/include"
    "${LIDAR_ALGORITHM_SOURCE}/include"
    "${LIDAR_ALGORITHM_SOURCE}/include/Math")
target_link_libraries(lidar-gimbal PRIVATE Qt6::Core "${PCAP_LIBRARY}")
set_target_properties(lidar-gimbal PROPERTIES SKIP_BUILD_RPATH TRUE)
