include_guard(GLOBAL)
include(FetchContent)
FetchContent_Declare(lidar_cdl5device
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/cdl5Device.git
    GIT_TAG f289bfeabaafefffc43c4cfd43ec23dcc63db4cb
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/cdl5Device")
FetchContent_Declare(lidar_tcm232device
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TCM232Device.git
    GIT_TAG ecd5c9620155cafdc4c94a97b5b832f83dfc40e8
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/TCM232Device")
FetchContent_Declare(lidar_rayshiningdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/RayshiningDevice.git
    GIT_TAG c582b7fc96c9bec04cafad8dff22aca358f747f9
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/RayshiningDevice")
FetchContent_Declare(lidar_sqafdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SqafDevice.git
    GIT_TAG 26f298bfd761f3fbdd0f78040fb9402235635d22
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SqafDevice")
FetchContent_Declare(lidar_mcztdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/McztDevice.git
    GIT_TAG 762d3c11d39587a55a96761adbec263a927dc189
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/McztDevice")
FetchContent_Declare(lidar_simgimbaldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimGimbalDevice.git
    GIT_TAG 54c2ae8a68bc2032e51d8e4a873da288ac9ffd62
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimGimbalDevice")
FetchContent_Declare(lidar_hfnldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/HfnlDevice.git
    GIT_TAG 2fa9902ae7b8d7721f5e5f0a37ef7a5ba7bb0e17
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/HfnlDevice")
FetchContent_Declare(lidar_lidarqdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/LidarQDevice.git
    GIT_TAG 18dde20ae1cc9d6468c3ff89520c85d8c882c646
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/LidarQDevice")
FetchContent_Declare(lidar_simcarddevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimCardDevice.git
    GIT_TAG 0f1327492249edc5ae2163c8fbbfe29ca70f2b57
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimCardDevice")
FetchContent_Declare(lidar_fixedtask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/FixedTask.git
    GIT_TAG f6dba0fc9ac33165911e9b9ed6f1d943446f7925
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/FixedTask")
FetchContent_Declare(lidar_cycletask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/CycleTask.git
    GIT_TAG 35ade58c7ff10f1c8be5587765cda44a3231afe1
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/CycleTask")
FetchContent_Declare(lidar_snaketask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SnakeTask.git
    GIT_TAG 89aab0fe7f56671c540bb45808e93ad85f18d9c1
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SnakeTask")
