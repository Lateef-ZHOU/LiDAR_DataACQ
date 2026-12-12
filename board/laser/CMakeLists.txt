cmake_minimum_required(VERSION 3.28)
project(LidarBoardLaser LANGUAGES CXX)

find_package(Qt6 6.8.3 REQUIRED COMPONENTS Core)
include(FetchContent)
set(HANDLECORE_WITH_SERIAL ON)
set(HANDLECORE_WITH_PCAP OFF)
FetchContent_Declare(lidar_handle_core
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/HandleCore.git
    GIT_TAG be2d310ecf48459b89529de8de3fc16351be7dea)
FetchContent_MakeAvailable(lidar_handle_core)
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG 373e384ef919323288a09fc05978d9a8a969b34f)
FetchContent_MakeAvailable(lidar_devicecore)
FetchContent_Declare(lidar_othfamily
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TaskCore.git
    GIT_TAG 3ba7cfe716ac2fb0475bc77726a459548d2045fe
    SOURCE_SUBDIR optional/oth-family)
FetchContent_MakeAvailable(lidar_othfamily)
FetchContent_Declare(lidar_rayshining
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/RayshiningDevice.git
    GIT_TAG 5a142fa618c4a01fa694a24a840c1ac003d1e7bd
    SOURCE_SUBDIR include)
FetchContent_MakeAvailable(lidar_rayshining)

if(NOT TARGET Boost::circular_buffer)
    find_package(Boost 1.88 QUIET CONFIG COMPONENTS circular_buffer)
endif()
if(NOT TARGET Boost::circular_buffer)
    set(BOOST_INCLUDE_LIBRARIES circular_buffer)
    FetchContent_Declare(boost
        URL https://github.com/boostorg/boost/releases/download/boost-1.88.0/boost-1.88.0-cmake.tar.xz
        URL_HASH SHA256=f48b48390380cfb94a629872346e3a81370dc498896f16019ade727ab72eb1ec)
    FetchContent_MakeAvailable(boost)
endif()

# Use the pinned device's parser and command implementation with the board's Qt Core.
# Only the QML registration metadata is omitted from the generated header.
set(device_header "${lidar_rayshining_SOURCE_DIR}/include/LaserDeviceT.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${device_header}")
file(READ "${device_header}" headless)
foreach(line IN ITEMS "#include <QtQml/qqmlregistration.h>" "#include <QtQml/qqml.h>"
        "QML_NAMED_ELEMENT(LaserProtocol)" "    QML_VALUE_TYPE(laserReply)")
    string(REPLACE "${line}\n" "" headless "${headless}")
endforeach()
set(headless_header "${CMAKE_CURRENT_BINARY_DIR}/LaserDeviceT.h")
file(CONFIGURE OUTPUT "${headless_header}" CONTENT "${headless}" @ONLY)

add_executable(lidar-laser main.cpp "${headless_header}"
    "${lidar_rayshining_SOURCE_DIR}/include/LaserHandle.h")
set_target_properties(lidar-laser PROPERTIES AUTOMOC ON)
target_include_directories(lidar-laser PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${lidar_rayshining_SOURCE_DIR}/include")
target_compile_features(lidar-laser PRIVATE cxx_std_20)
target_compile_definitions(lidar-laser PRIVATE QT_NO_KEYWORDS)
target_link_libraries(lidar-laser PRIVATE Lidar::OthFamily Lidar::Serial Boost::circular_buffer)
