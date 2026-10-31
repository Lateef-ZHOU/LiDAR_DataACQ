include_guard(GLOBAL)
include(FetchContent)
FetchContent_Declare(lidar_cdl5device
    # 新官邸尚未发布，从相邻 Git 仓库固定获取，不复制源码到应用。
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../cdl5Device"
    GIT_TAG 4f802cca4ae72ba467e6d51471e1ccecb4a41b52
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/cdl5Device")
FetchContent_Declare(lidar_rayshiningdevice
    # 本地业务地址对照，固定相邻 Git 提交；发布时恢复远端地址。
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../RayshiningDevice"
    GIT_TAG a52e4476eb5bf6ed2abe27e2132e4f44386f7d10
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/RayshiningDevice")
FetchContent_Declare(lidar_sqafdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SqafDevice.git
    GIT_TAG 9f2e4fdfbcaee661c60ec17330a736596a6dac71
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SqafDevice")
FetchContent_Declare(lidar_mcztdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/McztDevice.git
    GIT_TAG 6b894d8b72067d1afb7170dd3aced89b68104f0a
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/McztDevice")
FetchContent_Declare(lidar_simgimbaldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimGimbalDevice.git
    GIT_TAG 8cad336a5bb0c31eb6423044c559950e33793ecb
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimGimbalDevice")
FetchContent_Declare(lidar_hfnldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/HfnlDevice.git
    GIT_TAG c9fbd5616c614d84d3875b1af0dedcf92d8b72cd
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/HfnlDevice")
FetchContent_Declare(lidar_lidarqdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/LidarQDevice.git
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
