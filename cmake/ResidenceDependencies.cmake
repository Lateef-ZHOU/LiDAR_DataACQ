include_guard(GLOBAL)
include(FetchContent)
FetchContent_Declare(lidar_cdl5device
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/cdl5Device.git
    GIT_TAG 2d7b836b232b7102ff42572bd67358dd5111a683
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/cdl5Device")
FetchContent_Declare(lidar_rayshiningdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/RayshiningDevice.git
    GIT_TAG c07b023ee2f1c6ab5c50a7f911df6e1ead20ba50
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/RayshiningDevice")
FetchContent_Declare(lidar_sqafdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SqafDevice.git
    GIT_TAG 5a8bbd2edadb78f2fcf2048835159be3d171e877
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SqafDevice")
FetchContent_Declare(lidar_mcztdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/McztDevice.git
    GIT_TAG 259bfb26b536d116283d81eea428165668e09489
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/McztDevice")
FetchContent_Declare(lidar_simgimbaldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimGimbalDevice.git
    GIT_TAG f332e4d22566d9f5ad0c2c1a1570a82c6d885a05
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimGimbalDevice")
FetchContent_Declare(lidar_hfnldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/HfnlDevice.git
    GIT_TAG eb1532754481b38d3f01e6bac7e761209131d5ac
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/HfnlDevice")
FetchContent_Declare(lidar_lidarqdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/LidarQDevice.git
    GIT_TAG 4d1f1eee2eb5e515c62959e6ef4258174af5375f
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/LidarQDevice")
FetchContent_Declare(lidar_simcarddevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimCardDevice.git
    GIT_TAG 5afdb5f433349e769ea0fff347c4c150b629b324
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimCardDevice")
FetchContent_Declare(lidar_fixedtask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/FixedTask.git
    GIT_TAG 69f1c50cf8f3ed21741cf28aee3d42051b87d1a8
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/FixedTask")
FetchContent_Declare(lidar_cycletask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/CycleTask.git
    GIT_TAG f8121d81ac131b9827de1e00f5380bf9d7daa787
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/CycleTask")
FetchContent_Declare(lidar_snaketask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SnakeTask.git
    GIT_TAG 0ae7d0c6f35b31589e1a4132d62247b514cfebd7
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SnakeTask")
