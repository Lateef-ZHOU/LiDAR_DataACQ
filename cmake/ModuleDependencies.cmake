include_guard(GLOBAL)
include(FetchContent)
# 公共模块全部固定到完整提交；调用方只 MakeAvailable 需要的目标。
# BINARY_DIR 保持部署扫描的稳定位置，源码仅由 FetchContent 持有。
FetchContent_Declare(lidar_algorithm
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/Algorithm.git
    GIT_TAG 001c3250b393ea32cb919591b2fbfb5ec421eedf
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG 2686df4ad1da92fcc4b4bde582cbeffc46a30040
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
FetchContent_Declare(lidar_familycore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TaskCore.git
    GIT_TAG 6433d81c793cee227adce7ca2e355197e4965202
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/FamilyCore")
FetchContent_Declare(lidar_uicore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/UICore.git
    GIT_TAG ac88c0c9fd037f2e2a62c62d033b05cf1814adfa
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/UICore")
FetchContent_Declare(lidar_chartcore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/ChartCore.git
    GIT_TAG 903d72c4448eb0999d9da9c9c6d49a8206ca8b48
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/ChartCore")
