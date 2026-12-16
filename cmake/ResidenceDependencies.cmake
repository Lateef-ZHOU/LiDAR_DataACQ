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

FetchContent_Declare(lidar_cdl5device
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/cdl5Device.git
    GIT_TAG c7e38f95d9801c58acf41659e89aded312d0f2be
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/cdl5Device")
FetchContent_Declare(lidar_tcm232device
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TCM232Device.git
    GIT_TAG cff50047105672e2a0d77185a256ae54cb33d5e4
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/TCM232Device")
FetchContent_Declare(lidar_rayshiningdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/RayshiningDevice.git
    GIT_TAG 5a142fa618c4a01fa694a24a840c1ac003d1e7bd
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/RayshiningDevice")
FetchContent_Declare(lidar_sqafdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SqafDevice.git
    GIT_TAG dc185cf980030adf3ff91a67f67f5e84f8457ba2
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SqafDevice")
FetchContent_Declare(lidar_mcztdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/McztDevice.git
    GIT_TAG 3ad2ac512128349b7fa0d358a9eb9df6267356a0
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/McztDevice")
FetchContent_Declare(lidar_simgimbaldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimGimbalDevice.git
    GIT_TAG 51fd69ce1d9de210ba4c8402105f6c67e52dbfa5
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimGimbalDevice")
FetchContent_Declare(lidar_hfnldevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/HfnlDevice.git
    GIT_TAG 07f15fc05f423817613c0300aea714b7b0fa3f4e
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/HfnlDevice")
FetchContent_Declare(lidar_lidarqdevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/LidarQDevice.git
    GIT_TAG 1d054a2b788adac76b50eb3fc494c1232d1eb8d0
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/LidarQDevice")
FetchContent_Declare(lidar_simcarddevice
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SimCardDevice.git
    GIT_TAG 02fd5bffa5cd065512ab7416e8b5ee22798acce5
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SimCardDevice")
FetchContent_Declare(lidar_fixedtask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/FixedTask.git
    GIT_TAG 4fd7a780bffe7e19714c28787d7a98c3f79cdc4f
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/FixedTask")
FetchContent_Declare(lidar_cycletask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/CycleTask.git
    GIT_TAG 072f67e589fb6b51ef26ac72808c4861899695ca
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/CycleTask")
FetchContent_Declare(lidar_snaketask
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/SnakeTask.git
    GIT_TAG 6b225189412cce543b7c53f487782f88d0ba33f9
    SOURCE_SUBDIR "${LIDAR_RESIDENCE_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/residences/SnakeTask")
