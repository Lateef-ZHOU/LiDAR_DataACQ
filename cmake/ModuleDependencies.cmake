include_guard(GLOBAL)
include(FetchContent)
# 公共模块全部固定到完整提交；调用方只 MakeAvailable 需要的目标。
# BINARY_DIR 保持部署扫描的稳定位置，源码仅由 FetchContent 持有。
FetchContent_Declare(lidar_algorithm
    # 本轮非均匀数据改动尚未发布，从相邻 Git 固定提交接入。
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../Algorithm"
    GIT_TAG 224c784117b775177a52d69fe0d61858b39ee867
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG b392e3fec0461ca9412a71f9f49a2a61a0516df0
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
FetchContent_Declare(lidar_taskcore
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../TaskCore"
    GIT_TAG c71d53b5248ec72c8109fd7df07103df7dd6a2c4
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/TaskCore")
FetchContent_Declare(lidar_uicore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/UICore.git
    GIT_TAG 5d4ccc10cadcf597932e3f68e5a5172d5b054a24
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/UICore")
FetchContent_Declare(lidar_chartcore
    GIT_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../ChartCore"
    GIT_TAG 80394d6fa4cfae9fa574f466d2a42b2d6852665c
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/ChartCore")
