include_guard(GLOBAL)
include(FetchContent)

# 本地独立仓库默认与应用并列；其他工作树/机器可显式传入 Git 仓库路径或 URL。
get_filename_component(_handle_core_default_repository "${CMAKE_CURRENT_LIST_DIR}/../../HandleCore" ABSOLUTE)
set(LIDAR_HANDLE_CORE_REPOSITORY "${_handle_core_default_repository}" CACHE STRING
    "HandleCore Git repository path or URL")

# 只随已验证的库提交显式升级，不追踪分支头。各验证入口共用本声明。
set(HANDLECORE_WITH_SERIAL ON)
FetchContent_Declare(lidar_handle_core
    GIT_REPOSITORY "${LIDAR_HANDLE_CORE_REPOSITORY}"
    GIT_TAG 65df91e893f25048a4bdf2f8a9315beb3b1b4bbf
)
FetchContent_MakeAvailable(lidar_handle_core)
