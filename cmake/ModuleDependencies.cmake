include_guard(GLOBAL)
include(FetchContent)
# 公共模块全部固定到完整提交；调用方只 MakeAvailable 需要的目标。
# BINARY_DIR 保持部署扫描的稳定位置，源码仅由 FetchContent 持有。
FetchContent_Declare(lidar_algorithm
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/Algorithm.git
    GIT_TAG 49408fc195df20066fb84e251ef1f5b6ae22944d
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG b25247814fd33445ac2463c832cb752fe5627bc3
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
FetchContent_Declare(lidar_familycore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TaskCore.git
    GIT_TAG abe45d68ef57f000e96fc8c5503959e0b707b0b8
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/FamilyCore")
FetchContent_Declare(lidar_uicore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/UICore.git
    GIT_TAG 3a855fdcfd12b33e8d7d1079090380f1c09183fc
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/UICore")
FetchContent_Declare(lidar_chartcore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/ChartCore.git
    GIT_TAG 6ef9911d8e2b5d26d90899aabd596a9732d7e2fe
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/ChartCore")
