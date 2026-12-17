cmake_minimum_required(VERSION 3.28)
project(LidarBoardWeb LANGUAGES NONE)

set(LIDAR_HTTP_MODULES_DIR "" CACHE PATH "Optional directory containing local HTTP-enabled module checkouts")
# Native HTTP is the only active Web packaging path. The old selector is
# accepted only when it requests native, so stale deployment scripts fail closed.
if(DEFINED LIDAR_BOARD_NATIVE_PACKAGE AND NOT LIDAR_BOARD_NATIVE_PACKAGE)
    message(FATAL_ERROR "The legacy Node package has been retired")
endif()
set(LIDAR_HTTP_SOURCE_SUBDIR http)
set(LIDAR_RESIDENCE_SOURCE_SUBDIR http)
include(../cmake/ModuleDependencies.cmake)
include(../cmake/ResidenceDependencies.cmake)

function(install_http_module dependency checkout name)
    if(LIDAR_HTTP_MODULES_DIR)
        set(source "${LIDAR_HTTP_MODULES_DIR}/${checkout}/http")
    else()
        FetchContent_MakeAvailable(${dependency})
        set(source "${${dependency}_SOURCE_DIR}/http")
    endif()
    foreach(path IN LISTS ARGN)
        if(NOT EXISTS "${source}/${path}")
            message(FATAL_ERROR "Missing native asset ${checkout}/http/${path} at ${source}")
        endif()
        get_filename_component(dir "${path}" DIRECTORY)
        install(FILES "${source}/${path}" DESTINATION "http/${name}/${dir}")
    endforeach()
endfunction()

if(LIDAR_HTTP_MODULES_DIR)
    set(lidar_common_ui "${LIDAR_HTTP_MODULES_DIR}/UICore/http")
else()
    FetchContent_MakeAvailable(lidar_uicore)
    set(lidar_common_ui "${lidar_uicore_SOURCE_DIR}/http")
endif()
install(FILES "${lidar_common_ui}/device.css" "${lidar_common_ui}/theme.css" "${lidar_common_ui}/workbench.css" DESTINATION http/ui)
if(LIDAR_HTTP_MODULES_DIR)
    set(lidar_ui_charts "${LIDAR_HTTP_MODULES_DIR}/UICore/http/charts")
else()
    FetchContent_GetProperties(lidar_uicore SOURCE_DIR lidar_ui_root)
    set(lidar_ui_charts "${lidar_ui_root}/http/charts")
endif()
install(FILES
    "${lidar_ui_charts}/trend.css" "${lidar_ui_charts}/trend.js" "${lidar_ui_charts}/spectrum.js"
    "${lidar_ui_charts}/radial-profile.js" "${lidar_ui_charts}/time-plot.js"
    "${lidar_ui_charts}/wind-barbs.js" "${lidar_ui_charts}/wind-mesh.js" DESTINATION http/charts)
install(FILES
    "${lidar_ui_charts}/vendor/echarts.common.min.js" "${lidar_ui_charts}/vendor/echarts.LICENSE"
    "${lidar_ui_charts}/vendor/echarts.NOTICE" "${lidar_ui_charts}/vendor/three.module.js"
    "${lidar_ui_charts}/vendor/three.core.js" "${lidar_ui_charts}/vendor/OrbitControls.js"
    "${lidar_ui_charts}/vendor/three.LICENSE" DESTINATION http/charts/vendor)
install_http_module(lidar_familycore FamilyCore task-ui form.html task.css task-settings.js)
install_http_module(lidar_mcztdevice McztDevice gimbal index.html gimbal.css)
install_http_module(lidar_tcm232device TCM232Device temperature index.html temperature.css)
install_http_module(lidar_rayshiningdevice RayshiningDevice laser index.html laser.css)
install_http_module(lidar_cdl5device cdl5Device cdl5 index.html app.css spectrum-frame.mjs worker.mjs
    local-files.mjs local-save.mjs client-zip.js wasm/cdl5.mjs wasm/cdl5.wasm)
install_http_module(lidar_fixedtask FixedTask fixed index.html)
install_http_module(lidar_cycletask CycleTask cycle index.html)
install_http_module(lidar_snaketask SnakeTask snake index.html)

install(FILES workbench/native/cdl5-main.js workbench/native/gimbal-main.js
        workbench/native/laser-main.js workbench/native/task-main.js workbench/native/temperature-main.js
        workbench/native/workbench-main.js workbench/native/device-connection.js
        workbench/native/device-connection.css workbench/native/combo-box.js
        DESTINATION board/workbench/native)
    install(PROGRAMS workbench/boot/lidar-board-native.launch workbench/boot/lidar-board-native.init
        workbench/boot/lidar-board-storage.init DESTINATION board/workbench/boot)
    install(FILES workbench/boot/lidar-board-native.env.example workbench/native/provision-operator.py
        DESTINATION board/workbench/boot)
install(FILES workbench/public/index.html workbench/public/favicon.ico
    DESTINATION board/workbench/public)

# A deployment package can carry the existing kernel-matched CDL5 module without rebuilding it.
set(LIDAR_CDL5_CTRL_MODULE "" CACHE FILEPATH "Kernel-matched cdl5-ctrl.ko to package")
if(LIDAR_CDL5_CTRL_MODULE)
    if(NOT EXISTS "${LIDAR_CDL5_CTRL_MODULE}" OR IS_DIRECTORY "${LIDAR_CDL5_CTRL_MODULE}")
        message(FATAL_ERROR "Invalid CDL5 kernel module: ${LIDAR_CDL5_CTRL_MODULE}")
    endif()
    install(FILES "${LIDAR_CDL5_CTRL_MODULE}" DESTINATION lib/modules RENAME cdl5-ctrl.ko)
endif()
