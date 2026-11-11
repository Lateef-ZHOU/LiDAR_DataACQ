include_guard(GLOBAL)
include(FetchContent)
# 公共模块全部固定到完整提交；调用方只 MakeAvailable 需要的目标。
# BINARY_DIR 保持部署扫描的稳定位置，源码仅由 FetchContent 持有。
FetchContent_Declare(lidar_algorithm
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/Algorithm.git
    GIT_TAG a7a3b8ae4b3447a5d838af2625ceabc464049811
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG 5a9a420d4d726916428741051290c9f9e614951f
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
FetchContent_Declare(lidar_taskcore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TaskCore.git
    GIT_TAG 89f1511f0982b8ed7a51348e629e4fa5482c31ca
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/TaskCore")
FetchContent_Declare(lidar_uicore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/UICore.git
    GIT_TAG ac88c0c9fd037f2e2a62c62d033b05cf1814adfa
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/UICore")
FetchContent_Declare(lidar_chartcore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/ChartCore.git
    GIT_TAG 903d72c4448eb0999d9da9c9c6d49a8206ca8b48
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/ChartCore")
