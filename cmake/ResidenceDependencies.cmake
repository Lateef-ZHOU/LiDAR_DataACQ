include_guard(GLOBAL)
include(FetchContent)
# 激光器尚未发布，使用旁边的本地独立仓库；仍按提交固定，不复制官邸源码。
set(LIDAR_RAYSHINING_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../RayshiningDevice" CACHE STRING "Local laser repository until publication")
FetchContent_Declare(lidar_rayshiningdevice
    GIT_REPOSITORY "${LIDAR_RAYSHINING_REPOSITORY}"
    GIT_TAG 8183c660f7c1199906008c30a18762e47f8871c2
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/RayshiningDevice")
FetchContent_Declare(lidar_sqafdevice
    # 连接简化尚未推送，固定相邻本地仓库提交；发布后改回 HTTPS。
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../SqafDevice"
    GIT_TAG 9f2e4fdfbcaee661c60ec17330a736596a6dac71
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SqafDevice")
FetchContent_Declare(lidar_mcztdevice
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../McztDevice"
    GIT_TAG 6b894d8b72067d1afb7170dd3aced89b68104f0a
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/McztDevice")
FetchContent_Declare(lidar_simgimbaldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimGimbalDevice.git
    GIT_TAG 8cad336a5bb0c31eb6423044c559950e33793ecb
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimGimbalDevice")
FetchContent_Declare(lidar_hfnldevice
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../HfnlDevice"
    GIT_TAG c9fbd5616c614d84d3875b1af0dedcf92d8b72cd
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/HfnlDevice")
FetchContent_Declare(lidar_lidarqdevice
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../LidarQDevice"
    GIT_TAG aeed6f2db559249fbe6abf8e2b74ee87ca8d0f76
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
