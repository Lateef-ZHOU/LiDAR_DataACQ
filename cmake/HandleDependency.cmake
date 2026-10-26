include_guard(GLOBAL)
include(FetchContent)

# 默认从公开仓库拉取；离线镜像或联调可显式传入包含锁定提交的 Git 仓库。
set(LIDAR_HANDLE_CORE_REPOSITORY "https://github.com/Lateef-ZHOU/HandleCore.git" CACHE STRING
    "HandleCore Git repository path or URL")

# 只随已验证的库提交显式升级，不追踪分支头。各验证入口共用本声明。
FetchContent_Declare(lidar_handle_core
    GIT_REPOSITORY "${LIDAR_HANDLE_CORE_REPOSITORY}"
    GIT_TAG 379401c85f0da11adde9a2f6fde8fe767fbae707
)
FetchContent_MakeAvailable(lidar_handle_core)
