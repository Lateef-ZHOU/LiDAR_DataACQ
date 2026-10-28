include_guard(GLOBAL)
include(FetchContent)
# 激光器尚未发布，使用旁边的本地独立仓库；仍按提交固定，不复制官邸源码。
set(LIDAR_RAYSHINING_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../RayshiningDevice" CACHE STRING "Local laser repository until publication")
FetchContent_Declare(lidar_rayshiningdevice
    GIT_REPOSITORY "${LIDAR_RAYSHINING_REPOSITORY}"
    GIT_TAG 20aacfce09f057ab1ec6b88e1be8084a90b2af4f
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/RayshiningDevice")
FetchContent_Declare(lidar_sqafdevice
    # 连接简化尚未推送，固定相邻本地仓库提交；发布后改回 HTTPS。
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../SqafDevice"
    GIT_TAG d6f4d3e01e72833f57784b1f2e6bfada8341bb74
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SqafDevice")
FetchContent_Declare(lidar_mcztdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/McztDevice.git
    GIT_TAG e940df5c160fbde52b6f3f801a0ba5314364be58
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/McztDevice")
FetchContent_Declare(lidar_simgimbaldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimGimbalDevice.git
    GIT_TAG 8cad336a5bb0c31eb6423044c559950e33793ecb
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimGimbalDevice")
FetchContent_Declare(lidar_hfnldevice
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../HfnlDevice"
    GIT_TAG 7564718322e0f995b219cb4efa731adb883db168
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/HfnlDevice")
FetchContent_Declare(lidar_lidarqdevice
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../LidarQDevice"
    GIT_TAG 1be127d796ccd49d2b382c90a6cda430ccda81c9
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/LidarQDevice")
FetchContent_Declare(lidar_simcarddevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimCardDevice.git
    GIT_TAG ba016b9b6129abd1f747c506786015aa882c9cc3
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimCardDevice")
FetchContent_Declare(lidar_fixedtask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/FixedTask.git
    GIT_TAG 705bafae11bb51efbac587012d4b8017e77cec36
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/FixedTask")
FetchContent_Declare(lidar_cycletask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/CycleTask.git
    GIT_TAG a96dfa44ea56ce9e57cac86ab23b6665a83e6ded
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/CycleTask")
FetchContent_Declare(lidar_snaketask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SnakeTask.git
    GIT_TAG 48d25657e69d693277d59fa44fa8395ae7857143
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SnakeTask")
