cmake_minimum_required(VERSION 3.28)
project(LidarTemperature LANGUAGES CXX)

include(FetchContent)
set(HANDLECORE_WITH_SERIAL ON)
set(HANDLECORE_WITH_PCAP OFF)
FetchContent_Declare(lidar_handle_core
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/HandleCore.git
    GIT_TAG be2d310ecf48459b89529de8de3fc16351be7dea)
FetchContent_MakeAvailable(lidar_handle_core)
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG 373e384ef919323288a09fc05978d9a8a969b34f
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
FetchContent_MakeAvailable(lidar_devicecore)

set(TCM232_WITH_SERIAL ON)
set(TCM232_WITH_DEVICE ON)
set(TCM232_WITH_QML OFF)
if(NOT LIDAR_TCM232_SOURCE)
    message(FATAL_ERROR "Set LIDAR_TCM232_SOURCE to the migrated TCM232Device checkout (52cff44 or later)")
endif()
add_subdirectory("${LIDAR_TCM232_SOURCE}" tcm232)

add_executable(lidar-temperature main.cpp)
target_link_libraries(lidar-temperature PRIVATE Lidar::Tcm232Device)

# The native transport is a separate opt-in target until Web/WS parity is accepted.
set(LIDAR_UICORE_NATIVE_SOURCE "" CACHE PATH "Local checkout of the UICore repository")
if(LIDAR_UICORE_NATIVE_SOURCE)
    if(NOT TARGET Lidar::UICoreNative)
        add_subdirectory("${LIDAR_UICORE_NATIVE_SOURCE}/http/native" uicore-native)
    endif()
    add_executable(lidar-temperature-native main.cpp NativeTemperatureUi.h)
    target_compile_definitions(lidar-temperature-native PRIVATE LIDAR_TEMPERATURE_NATIVE_HTTP)
    target_link_libraries(lidar-temperature-native PRIVATE Lidar::Tcm232Device Lidar::UICoreNative)
endif()
