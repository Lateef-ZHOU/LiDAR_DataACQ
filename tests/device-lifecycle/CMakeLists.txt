cmake_minimum_required(VERSION 3.28)
project(DeviceLifecycleProbe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(REPO "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(CMAKE_PREFIX_PATH "C:/CPPLibrary/Qt/6.11.2/msvc2022_64"
    "C:/CPPLibrary/NPCap" "C:/CPPLibrary/libserialport")
find_package(Qt6 REQUIRED COMPONENTS Quick GuiPrivate Test)
find_package(libserialport REQUIRED)
find_package(NPCap REQUIRED)
find_package(OpenMP REQUIRED)
include("${REPO}/cmake/HandleDependency.cmake")
file(GLOB_RECURSE HEADERS "${REPO}/include/*.h")
add_executable(device_lifecycle_probe probe.cpp ${HEADERS})
target_include_directories(device_lifecycle_probe PRIVATE "${REPO}/include"
    "${REPO}/include/UI/Chart/Base" "${REPO}/include/UI/Chart/Surface")
target_compile_definitions(device_lifecycle_probe PRIVATE QT_NO_KEYWORDS NOMINMAX)
target_compile_options(device_lifecycle_probe PRIVATE /W4 /WX /utf-8 /external:W0 /MP4)
target_link_libraries(device_lifecycle_probe PRIVATE Lidar::HandleCore Qt6::Quick Qt6::GuiPrivate Qt6::Test
    libserialport::libserialport NPCap::wpcap NPCap::Packet OpenMP::OpenMP_CXX)
# 显式构建这两个目标应失败：分别验证漏写流钩子时无法实例化。
foreach(hook IN ITEMS stream decode)
    add_library(reject_missing_${hook} OBJECT EXCLUDE_FROM_ALL probe.cpp)
    string(TOUPPER "${hook}" upper_hook)
    target_compile_definitions(reject_missing_${hook} PRIVATE QT_NO_KEYWORDS NOMINMAX PROBE_MISSING_${upper_hook})
    target_include_directories(reject_missing_${hook} PRIVATE "${REPO}/include"
        "${REPO}/include/UI/Chart/Base" "${REPO}/include/UI/Chart/Surface")
    target_compile_options(reject_missing_${hook} PRIVATE /W4 /WX /utf-8 /external:W0 /MP4)
    target_link_libraries(reject_missing_${hook} PRIVATE Lidar::HandleCore Qt6::Quick Qt6::GuiPrivate Qt6::Test
        libserialport::libserialport NPCap::wpcap NPCap::Packet OpenMP::OpenMP_CXX)
endforeach()
enable_testing()
add_test(NAME device_lifecycle COMMAND device_lifecycle_probe)
add_test(NAME task_sequences COMMAND device_lifecycle_probe --task-sequences)
set_tests_properties(device_lifecycle PROPERTIES TIMEOUT 45)
set_tests_properties(task_sequences PROPERTIES TIMEOUT 120)
set_tests_properties(device_lifecycle task_sequences PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1;PATH=C:/CPPLibrary/Qt/6.11.2/msvc2022_64/bin\;C:/CPPLibrary/libserialport/bin\;C:/Windows/System32/Npcap\;$ENV{PATH}")
