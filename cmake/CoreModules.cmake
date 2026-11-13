include_guard(GLOBAL)
# 调用方先选择 HandleCore 可选模块；本入口不暗开传输依赖或界面。
include("${CMAKE_CURRENT_LIST_DIR}/ModuleDependencies.cmake")
FetchContent_MakeAvailable(lidar_algorithm lidar_devicecore lidar_familycore)
