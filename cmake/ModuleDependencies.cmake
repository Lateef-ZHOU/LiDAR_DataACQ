include_guard(GLOBAL)
include(FetchContent)
# 公共模块全部固定到完整提交；调用方只 MakeAvailable 需要的目标。
# BINARY_DIR 保持部署扫描的稳定位置，源码仅由 FetchContent 持有。
FetchContent_Declare(lidar_algorithm
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/Algorithm.git
    GIT_TAG 652b2b427d815030f58346ed05fe6735da649b2e
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
FetchContent_Declare(lidar_devicecore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/DeviceCore.git
    GIT_TAG 373e384ef919323288a09fc05978d9a8a969b34f
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
# The published board package keeps its verified HTTP/task pin. The native
# default uses FamilyCore's owned WindProfileFrame header.
if(LIDAR_HTTP_SOURCE_SUBDIR)
    set(lidar_familycore_pin e1cbf0586ca7d66c0cf84ae71865157199aafdbd)
else()
    set(lidar_familycore_pin c4a0b195ea6d5e93eeac9021b6f16ddc0747f7d5)
endif()
FetchContent_Declare(lidar_familycore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/TaskCore.git
    GIT_TAG ${lidar_familycore_pin}
    SOURCE_SUBDIR "${LIDAR_HTTP_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/FamilyCore")

FetchContent_Declare(lidar_uicore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/UICore.git
    GIT_TAG 0c72c8eba5b669bf47bad587adb186fd17b34b95
    SOURCE_SUBDIR "${LIDAR_HTTP_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/UICore")
FetchContent_Declare(lidar_chartcore
    GIT_REPOSITORY https://github.com/Lateef-ZHOU/ChartCore.git
    GIT_TAG bb67344ec32016c3d606f8aab79c1cf884b30d21
    SOURCE_SUBDIR "${LIDAR_HTTP_SOURCE_SUBDIR}"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/modules/ChartCore")
