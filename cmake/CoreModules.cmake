include_guard(GLOBAL)
# 调用方先选择 HandleCore 可选模块；本入口不暗开任何传输依赖或界面。
set(_lidar_modules "${CMAKE_CURRENT_LIST_DIR}/../modules")
add_subdirectory("${_lidar_modules}/Algorithm" "${CMAKE_CURRENT_BINARY_DIR}/modules/Algorithm")
add_subdirectory("${_lidar_modules}/DeviceCore" "${CMAKE_CURRENT_BINARY_DIR}/modules/DeviceCore")
add_subdirectory("${_lidar_modules}/TaskCore" "${CMAKE_CURRENT_BINARY_DIR}/modules/TaskCore")
