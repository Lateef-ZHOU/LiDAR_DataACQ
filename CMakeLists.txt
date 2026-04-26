cmake_minimum_required(VERSION 3.16)
project(LiDAR_DataACQ VERSION 7.0 LANGUAGES CXX)

# 禁止内部构建，必须使用外部构建
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
            "内部构建(in-source build)不被允许。请使用外部构建(out-of-source build):\n"
            "  mkdir build && cd build && cmake ..\n"
            "  或删除当前构建目录: rm -rf CMakeFiles/ CMakeCache.txt"
    )
endif ()

set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release")

# 依赖搜索路径
if (MSVC)
    set(CMAKE_PREFIX_PATH
            "C:/CPPLibrary/Qt/6.11.0/msvc2022_64"
            "C:/CPPLibrary/NPCap"
            "C:/CPPLibrary/VisualizationToolkit"
            "C:/CPPLibrary/QCustomPlot"
    )
else ()
    set(CMAKE_PREFIX_PATH
            "C:/CPPLibrary/Qt/6.11.0/llmv-mingw——64"
            "C:/CPPLibrary/NPCap"
            "C:/CPPLibrary/VisualizationToolkit"
            "C:/CPPLibrary/QCustomPlot"
    )

endif ()

# 寻找依赖
find_package(Qt6 REQUIRED COMPONENTS
        Widgets
        SerialPort
)
find_package(NPCap REQUIRED)
set(VTK_COMPONENTS
        CommonCore
        CommonDataModel
        FiltersGeometry
        RenderingCore
        RenderingOpenGL2
        RenderingAnnotation
        GUISupportQt
        InteractionStyle
)
find_package(VTK REQUIRED COMPONENTS ${VTK_COMPONENTS})
find_package(QCustomPlot REQUIRED)

# ============================================================
# 头文件
# ============================================================
set(INCLUDE_FILES
        # 参数对象
        ${CMAKE_SOURCE_DIR}/include/Params/ParamForLineEdit.h
        ${CMAKE_SOURCE_DIR}/include/Params/RangeForLineEdit.h
        ${CMAKE_SOURCE_DIR}/include/Params/ListForComboBox.h
        ${CMAKE_SOURCE_DIR}/include/Params/ParamForSlider.h
        # ${CMAKE_SOURCE_DIR}/include/Params/Composite/OffsetFourAxisACQingParam.h

        # 全局配置
        ${CMAKE_SOURCE_DIR}/include/AppConfig.h
        ${CMAKE_SOURCE_DIR}/include/AppParamStore.h
        ${CMAKE_SOURCE_DIR}/include/AppWindow.h
        ${CMAKE_SOURCE_DIR}/include/Widgets/AppStatusBar.h
        # ${CMAKE_SOURCE_DIR}/include/MainWidget.h

        # DAQ
        ${CMAKE_SOURCE_DIR}/include/DAQManager/DAQStaticToolkit.h
        ${CMAKE_SOURCE_DIR}/include/DAQManager/DAQNPCapture.h
        ${CMAKE_SOURCE_DIR}/include/DAQManager/DAQManager.h
        ${CMAKE_SOURCE_DIR}/include/AppUIStore.h

        # # PTZ

        # # RUN

        # # PLT
)

# ============================================================
# 源文件
# ============================================================
set(SRC_FILES
        ${CMAKE_SOURCE_DIR}/src/LiDAR_DataACQ.cpp
        ${CMAKE_SOURCE_DIR}/src/AppWindow.cpp

        # DAQ
        ${CMAKE_SOURCE_DIR}/src/DAQManager/DAQStaticToolkit.cpp
        ${CMAKE_SOURCE_DIR}/src/DAQManager/DAQNPCapture.cpp
        ${CMAKE_SOURCE_DIR}/src/DAQManager/DAQManager.cpp

        # PTZ

        # RUN

        # PLT

        # Status

        # Widgets
)

qt_add_executable(LiDAR_DataACQ MANUAL_FINALIZATION WIN32
        ${INCLUDE_FILES}
        ${SRC_FILES}
        ${REC_FILES}
)

find_package(OpenMP)
if (OpenMP_CXX_FOUND)
    target_link_libraries(LiDAR_DataACQ PRIVATE OpenMP::OpenMP_CXX)
endif ()

target_include_directories(LiDAR_DataACQ PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/include/Params
        ${CMAKE_SOURCE_DIR}/include/Params/Composite
        ${CMAKE_SOURCE_DIR}/include/Widgets
        ${CMAKE_SOURCE_DIR}/include/DAQTabWidget
        ${CMAKE_SOURCE_DIR}/include/PTZTabWidget
        ${CMAKE_SOURCE_DIR}/include/RUNTabWidget
        ${CMAKE_SOURCE_DIR}/include/PLTTabWidget
        ${CMAKE_SOURCE_DIR}/include/DAQManager
        ${CMAKE_SOURCE_DIR}/include/PTZManager
        ${CMAKE_SOURCE_DIR}/include/RUNManager
        ${CMAKE_SOURCE_DIR}/include/PLTManager
)

target_link_libraries(LiDAR_DataACQ PRIVATE
        Qt6::Widgets
        Qt6::SerialPort
        QCustomPlot::qcustomplot
        NPCap::wpcap
        NPCap::Packet
        ${VTK_LIBRARIES}
)

vtk_module_autoinit(
        TARGETS LiDAR_DataACQ
        MODULES ${VTK_LIBRARIES}
)

qt_finalize_executable(LiDAR_DataACQ)
