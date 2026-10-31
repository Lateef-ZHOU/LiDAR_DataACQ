include_guard(GLOBAL)
include(FetchContent)

# 本地临时接收日志：固定相邻 Git 提交；核查后删除诊断并恢复公开仓库。
set(LIDAR_HANDLE_CORE_REPOSITORY "${CMAKE_CURRENT_LIST_DIR}/../../HandleCore" CACHE STRING
    "HandleCore Git repository path or URL")

# 只随已验证的库提交显式升级，不追踪分支头。各验证入口共用本声明。
FetchContent_Declare(lidar_handle_core
    GIT_REPOSITORY "${LIDAR_HANDLE_CORE_REPOSITORY}"
    GIT_TAG 06ad5d973ec3ff7c6a29feb469b2c3ef25cbcda2
)
FetchContent_MakeAvailable(lidar_handle_core)
