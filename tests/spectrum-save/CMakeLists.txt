cmake_minimum_required(VERSION 3.28)
project(SpectrumSaveProbe LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_PREFIX_PATH "C:/CPPLibrary/Qt/6.11.2/msvc2022_64")
find_package(Qt6 REQUIRED COMPONENTS Core CorePrivate Test)
find_package(OpenMP REQUIRED)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../modules/Algorithm" "modules/Algorithm")
add_executable(spectrum_save_probe probe.cpp)
# Save helper uses the shared timestamp alias, not QML registration.
target_include_directories(spectrum_save_probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../include" "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/DeviceCore/include")
target_compile_definitions(spectrum_save_probe PRIVATE QT_NO_KEYWORDS NOMINMAX)
target_compile_options(spectrum_save_probe PRIVATE /W4 /WX /utf-8 /external:W0 /MP4)
# 仅测试用文件引擎模拟短写/刷新失败，生产 AcqSaver 不增加测试接口。
target_link_libraries(spectrum_save_probe PRIVATE Lidar::Algorithm Qt6::Core Qt6::CorePrivate Qt6::Test OpenMP::OpenMP_CXX)
enable_testing()
add_test(NAME spectrum_save COMMAND spectrum_save_probe)
set_tests_properties(spectrum_save PROPERTIES TIMEOUT 30
    ENVIRONMENT "PATH=C:/CPPLibrary/Qt/6.11.2/msvc2022_64/bin\;$ENV{PATH}")
