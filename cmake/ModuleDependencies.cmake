include_guard(GLOBAL)
include(FetchContent)
# 公共模块全部固定到完整提交；调用方只 MakeAvailable 需要的目标。
# BINARY_DIR 保持部署扫描的稳定位置，源码仅由 FetchContent 持有。
FetchContent_Declare(lidar_algorithm
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/Algorithm.git
    GIT_TAG 00244abaf8fdabb6ad6bf2d2b875af4e60522a4f
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG 5c63ec5c501d83a15daa65a41dca438ee4ff330f
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
FetchContent_Declare(lidar_taskcore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TaskCore.git
    GIT_TAG 04b7279ba5d03396729f28aa9a717ff6785f7041
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/TaskCore")
FetchContent_Declare(lidar_uicore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/UICore.git
    GIT_TAG bc9f330c8442169c4dd0fc10b5b7fbb5e7eeecb8
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/UICore")
FetchContent_Declare(lidar_chartcore
    # 激光器趋势图尚未推送；当前固定相邻本地库提交，发布后改回 HTTPS。
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../ChartCore"
    GIT_TAG 5fd7a0663319e085089b6011510a6624ffb0708d
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/ChartCore")
