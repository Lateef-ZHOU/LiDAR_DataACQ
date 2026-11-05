include_guard(GLOBAL)
include(FetchContent)
# 公共模块全部固定到完整提交；调用方只 MakeAvailable 需要的目标。
# BINARY_DIR 保持部署扫描的稳定位置，源码仅由 FetchContent 持有。
FetchContent_Declare(lidar_algorithm
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/Algorithm.git
    GIT_TAG 3161796b7c5fa9231f0c16f094e281f3535336b4
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG 040ee207bbe9556a1b9b8cbd8117e7c93fbc3001
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
FetchContent_Declare(lidar_taskcore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TaskCore.git
    GIT_TAG 840c67b5c25da0a21e083b953486962593621e8b
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/TaskCore")
FetchContent_Declare(lidar_uicore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/UICore.git
    GIT_TAG a6969fbe10322a112b3711f75fb7960563b3ffe6
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/UICore")
FetchContent_Declare(lidar_chartcore
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../ChartCore"
    GIT_TAG d1a256590ab0ebab63a23cb18986eed4343a1fe7
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/ChartCore")
