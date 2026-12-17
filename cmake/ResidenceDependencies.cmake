include_guard(GLOBAL)
include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/LocalResidenceSources.cmake")
lidar_default_fetchcontent_residence(DEVICE cdl5Device)
lidar_default_fetchcontent_residence(DEVICE TCM232Device)
lidar_default_fetchcontent_residence(DEVICE RayshiningDevice)
lidar_default_fetchcontent_residence(DEVICE SqafDevice)
lidar_default_fetchcontent_residence(DEVICE McztDevice)
lidar_default_fetchcontent_residence(DEVICE SimGimbalDevice)
lidar_default_fetchcontent_residence(DEVICE HfnlDevice)
lidar_default_fetchcontent_residence(DEVICE LidarQDevice)
lidar_default_fetchcontent_residence(DEVICE SimCardDevice)
lidar_default_fetchcontent_residence(TASK FixedTask)
lidar_default_fetchcontent_residence(TASK CycleTask)
lidar_default_fetchcontent_residence(TASK SnakeTask)

# Native production Web has later CDL5 browser assets than the driver baseline.
set(lidar_cdl5_pin 15e80c203cebe3ca776a3063c5a8357c762c87b9)
if(LIDAR_RESIDENCE_SOURCE_SUBDIR STREQUAL "http")
    set(lidar_cdl5_pin fd78935748f4376708d7a181783bb4eee2f0e6f1)
endif()
FetchContent_Declare(lidar_cdl5device
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/cdl5Device.git
    GIT_TAG ${lidar_cdl5_pin}
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/cdl5Device")
FetchContent_Declare(lidar_tcm232device
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TCM232Device.git
    GIT_TAG 1832e427a044012ec9e0f65c6a21108f790a61f4
    SOURCE_SUBDIR "${LIDAR_HTTP_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/TCM232Device")
FetchContent_Declare(lidar_rayshiningdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/RayshiningDevice.git
    GIT_TAG 93d12a6766252a5648decf303d76a822e1b47595
    SOURCE_SUBDIR "${LIDAR_HTTP_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/RayshiningDevice")
FetchContent_Declare(lidar_sqafdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SqafDevice.git
    GIT_TAG dc185cf980030adf3ff91a67f67f5e84f8457ba2
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SqafDevice")
FetchContent_Declare(lidar_mcztdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/McztDevice.git
    GIT_TAG 9278103d8a5aa71b1b9a9152dc92b6b5c56cd4c9
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/McztDevice")
FetchContent_Declare(lidar_simgimbaldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimGimbalDevice.git
    GIT_TAG 51fd69ce1d9de210ba4c8402105f6c67e52dbfa5
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimGimbalDevice")
FetchContent_Declare(lidar_hfnldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/HfnlDevice.git
    GIT_TAG 5cec8f7af93bf27c58acbe17b9aa834ba08cc44d
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/HfnlDevice")
FetchContent_Declare(lidar_lidarqdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/LidarQDevice.git
    GIT_TAG d5ac1f31e4ac1c968a5e1971299d6947262c38fc
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/LidarQDevice")
FetchContent_Declare(lidar_simcarddevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimCardDevice.git
    GIT_TAG 97353675e9e4133d7db30dbf7fcd94a9bb5a6808
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimCardDevice")
FetchContent_Declare(lidar_fixedtask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/FixedTask.git
    GIT_TAG 242a3a59c4893de7131dab2441d6a4aab7e6507a
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/FixedTask")
FetchContent_Declare(lidar_cycletask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/CycleTask.git
    GIT_TAG 9c6fff4a3a8ce4bf7128bd6e9f1497539e0708d2
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/CycleTask")
FetchContent_Declare(lidar_snaketask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SnakeTask.git
    GIT_TAG e9c338a489f2ee2d23a3c11b5caaa474c8318bb8
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SnakeTask")
