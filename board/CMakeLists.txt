cmake_minimum_required(VERSION 3.28)
project(LidarBoardWeb LANGUAGES NONE)

get_filename_component(sibling_checkouts "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(LIDAR_HTTP_MODULES_DIR "${sibling_checkouts}" CACHE PATH "Directory containing the HTTP-enabled module checkouts")

function(install_http_module checkout name entry)
    set(source "${LIDAR_HTTP_MODULES_DIR}/${checkout}/http/")
    if(NOT EXISTS "${source}${entry}")
        message(FATAL_ERROR "HTTP entry for ${checkout} is missing at ${source}${entry}")
    endif()
    install(DIRECTORY "${source}" DESTINATION "http/${name}"
        PATTERN "README.md" EXCLUDE)
endfunction()

install_http_module(UICore ui assets.mjs)
install_http_module(ChartCore charts assets.mjs)
install_http_module(FamilyCore task-ui form.html)
install_http_module(McztDevice gimbal page.mjs)
install_http_module(TCM232Device temperature page.mjs)
install_http_module(RayshiningDevice laser page.mjs)
install_http_module(cdl5Device cdl5 page.mjs)
install_http_module(FixedTask fixed index.html)
install_http_module(CycleTask cycle index.html)
install_http_module(SnakeTask snake index.html)

install(FILES workbench/serve.mjs workbench/web.mjs workbench/runtime.mjs workbench/serial-connection.mjs
    workbench/package.json workbench/package-lock.json DESTINATION board/workbench)
install(DIRECTORY workbench/public/ DESTINATION board/workbench/public)
install(FILES workbench/boot/nginx.conf DESTINATION board/workbench/boot)
install(PROGRAMS workbench/boot/lidar-board-web.init DESTINATION board/workbench/boot)
