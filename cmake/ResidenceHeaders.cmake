include_guard(GLOBAL)
# 无界面的 Collector/协议探针只读取官邸头，不配置其页面目标；版本仍共用唯一声明。
set(LIDAR_RESIDENCE_SOURCE_SUBDIR source-only)
include("${CMAKE_CURRENT_LIST_DIR}/ResidenceDependencies.cmake")
unset(LIDAR_RESIDENCE_SOURCE_SUBDIR)
set(LIDAR_RESIDENCE_HEADER_PATHS)
foreach(residence sqafdevice mcztdevice simgimbaldevice hfnldevice lidarqdevice simcarddevice cdl5device)
    FetchContent_MakeAvailable(lidar_${residence})
    list(APPEND LIDAR_RESIDENCE_HEADER_PATHS "${lidar_${residence}_SOURCE_DIR}/include")
endforeach()

# 仿真传输及其 Qt 元对象由官邸提供；无界面探针只配置 Handle 子目录。
foreach(residence simgimbaldevice simcarddevice)
    add_subdirectory("${lidar_${residence}_SOURCE_DIR}/handle" "${CMAKE_CURRENT_BINARY_DIR}/residence-handles/${residence}")
endforeach()
