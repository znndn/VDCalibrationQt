cmake_minimum_required(VERSION 3.21)

project(VDCalibrationQt
    VERSION 0.1.0
    DESCRIPTION "VDCalibrationTools Qt 6 QWidgets Refactor"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)

qt_standard_project_setup()

set(PROJECT_SOURCES
    src/main.cpp
    src/core/UiTypes.h
    src/ui/PlaceholderCanvas.h
    src/ui/PlaceholderCanvas.cpp
    src/ui/DeviceConnectionPanel.h
    src/ui/DeviceConnectionPanel.cpp
    src/ui/DeviceConnectionPanel.ui
    src/ui/NodeSelectionPanel.h
    src/ui/NodeSelectionPanel.cpp
    src/ui/NodeSelectionPanel.ui
    src/ui/AdminLoginPanel.h
    src/ui/AdminLoginPanel.cpp
    src/ui/AdminLoginPanel.ui
    src/ui/ModeSelectPanel.h
    src/ui/ModeSelectPanel.cpp
    src/ui/ModeSelectPanel.ui
    src/ui/DataViewPanel.h
    src/ui/DataViewPanel.cpp
    src/ui/DataViewPanel.ui
    src/ui/CalibrationPanel.h
    src/ui/CalibrationPanel.cpp
    src/ui/CalibrationPanel.ui
    src/ui/AbnormalTestPanel.h
    src/ui/AbnormalTestPanel.cpp
    src/ui/AbnormalTestPanel.ui
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/MainWindow.ui
)

qt_add_executable(VDCalibrationQt
    WIN32
    ${PROJECT_SOURCES}
)

target_include_directories(VDCalibrationQt PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(VDCalibrationQt PRIVATE
    Qt6::Widgets
)

if(MSVC)
    target_compile_options(VDCalibrationQt PRIVATE
        /utf-8
        /W4
        /permissive-
    )
    target_compile_definitions(VDCalibrationQt PRIVATE
        UNICODE
        _UNICODE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
else()
    target_compile_options(VDCalibrationQt PRIVATE
        -Wall -Wextra -Wpedantic
    )
endif()

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(VDCalibrationQt)
endif()
