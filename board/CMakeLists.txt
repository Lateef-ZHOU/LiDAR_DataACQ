cmake_minimum_required(VERSION 3.28)
project(LidarBoardWeb LANGUAGES NONE)

set(LIDAR_HTTP_MODULES_DIR "" CACHE PATH "Optional directory containing local HTTP-enabled module checkouts")
option(LIDAR_BOARD_NATIVE_PACKAGE "Stage a native-only board web asset and launcher tree" OFF)
set(LIDAR_HTTP_SOURCE_SUBDIR http)
set(LIDAR_RESIDENCE_SOURCE_SUBDIR http)
include(../cmake/ModuleDependencies.cmake)
include(../cmake/ResidenceDependencies.cmake)

function(install_http_module dependency checkout name entry)
    if(LIDAR_HTTP_MODULES_DIR)
        set(source "${LIDAR_HTTP_MODULES_DIR}/${checkout}/http/")
    else()
        FetchContent_MakeAvailable(${dependency})
        set(source "${${dependency}_SOURCE_DIR}/http/")
    endif()
    if(NOT EXISTS "${source}${entry}")
        message(FATAL_ERROR "HTTP entry for ${checkout} is missing at ${source}${entry}")
    endif()
    if(LIDAR_BOARD_NATIVE_PACKAGE)
        set(native_excludes PATTERN "page.mjs" EXCLUDE PATTERN "assets.mjs" EXCLUDE
            PATTERN "spectrum-store.mjs" EXCLUDE)
    endif()
    install(DIRECTORY "${source}" DESTINATION "http/${name}"
        PATTERN "README.md" EXCLUDE
        ${native_excludes}
        ${ARGN})
endfunction()

install_http_module(lidar_uicore UICore ui assets.mjs PATTERN "charts" EXCLUDE PATTERN "native" EXCLUDE)
if(LIDAR_HTTP_MODULES_DIR)
    set(lidar_ui_charts "${LIDAR_HTTP_MODULES_DIR}/UICore/http/charts/")
else()
    FetchContent_GetProperties(lidar_uicore SOURCE_DIR lidar_ui_root)
    set(lidar_ui_charts "${lidar_ui_root}/http/charts/")
endif()
if(NOT EXISTS "${lidar_ui_charts}assets.mjs")
    message(FATAL_ERROR "UICore HTTP charts are missing at ${lidar_ui_charts}assets.mjs")
endif()
if(LIDAR_BOARD_NATIVE_PACKAGE)
    install(DIRECTORY "${lidar_ui_charts}" DESTINATION "http/charts" PATTERN "assets.mjs" EXCLUDE)
else()
    install(DIRECTORY "${lidar_ui_charts}" DESTINATION "http/charts")
endif()
install_http_module(lidar_familycore FamilyCore task-ui form.html)
install_http_module(lidar_mcztdevice McztDevice gimbal page.mjs)
install_http_module(lidar_tcm232device TCM232Device temperature page.mjs)
install_http_module(lidar_rayshiningdevice RayshiningDevice laser page.mjs)
install_http_module(lidar_cdl5device cdl5Device cdl5 page.mjs)
install_http_module(lidar_fixedtask FixedTask fixed index.html)
install_http_module(lidar_cycletask CycleTask cycle index.html)
install_http_module(lidar_snaketask SnakeTask snake index.html)

if(LIDAR_BOARD_NATIVE_PACKAGE)
    install(FILES workbench/native/cdl5-main.js workbench/native/gimbal-main.js
        workbench/native/laser-main.js workbench/native/task-main.js workbench/native/temperature-main.js
        workbench/native/workbench-main.js
        DESTINATION board/workbench/native)
    install(PROGRAMS workbench/boot/lidar-board-native.launch workbench/boot/lidar-board-native.init
        workbench/boot/lidar-board-storage.init DESTINATION board/workbench/boot)
    install(FILES workbench/boot/lidar-board-native.env.example workbench/native/provision-operator.py
        DESTINATION board/workbench/boot)
else()
install(FILES workbench/serve.mjs workbench/web.mjs workbench/runtime.mjs workbench/serial-connection.mjs
    workbench/package.json workbench/package-lock.json DESTINATION board/workbench)

install(FILES workbench/boot/nginx.conf workbench/boot/README.md DESTINATION board/workbench/boot)
install(PROGRAMS workbench/boot/lidar-board-web.init workbench/boot/lidar-board-storage.init
    DESTINATION board/workbench/boot)
    install(FILES workbench/public/workbench.js DESTINATION board/workbench/public)
endif()
install(FILES workbench/public/index.html
    DESTINATION board/workbench/public)

# A deployment package can carry the existing kernel-matched CDL5 module without rebuilding it.
set(LIDAR_CDL5_CTRL_MODULE "" CACHE FILEPATH "Kernel-matched cdl5-ctrl.ko to package")
if(LIDAR_CDL5_CTRL_MODULE)
    if(NOT EXISTS "${LIDAR_CDL5_CTRL_MODULE}" OR IS_DIRECTORY "${LIDAR_CDL5_CTRL_MODULE}")
        message(FATAL_ERROR "Invalid CDL5 kernel module: ${LIDAR_CDL5_CTRL_MODULE}")
    endif()
    install(FILES "${LIDAR_CDL5_CTRL_MODULE}" DESTINATION lib/modules RENAME cdl5-ctrl.ko)
endif()
