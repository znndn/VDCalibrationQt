cmake_minimum_required(VERSION 3.21)

project(VDCalibrationQt
    VERSION 0.9.0
    DESCRIPTION "VDCalibrationTools Qt 6 QWidgets Refactor"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
option(VD_OFFLINE_ONLY "Build the demo without serial connection or the hardware recorder" OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Concurrent SerialPort Network)

if(MSVC AND POLICY CMP0156 AND NOT DEFINED QT_FORCE_CMP0156_TO_VALUE)
    # Avoid Qt 6.9.x forcing CMP0156 to OLD (deprecated in CMake 4.x) on MSVC.
    set(QT_FORCE_CMP0156_TO_VALUE "NEW")
endif()

qt_standard_project_setup()

set(PROJECT_SOURCES
    src/main.cpp
    src/ui/Workbench.cpp
    src/core/UiTypes.h
    src/ui/Theme.h
    src/ui/Theme.cpp
    src/ui/Plot2DWidget.h
    src/ui/Plot2DWidget.cpp
    src/ui/Plot3DWidget.h
    src/ui/Plot3DWidget.cpp
    src/ui/FigureGridWidget.h
    src/ui/FigureGridWidget.cpp
    src/ui/BodyTopologyWidget.h
    src/ui/BodyTopologyWidget.cpp
    src/ui/ResultViewAdapter.h
    src/ui/ResultViewAdapter.cpp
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
    Qt6::Widgets Qt6::Concurrent Qt6::SerialPort Qt6::Network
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
include(CTest)
add_library(vdcore STATIC src/core/Session.cpp src/core/RecordingQueue.cpp)
target_include_directories(vdcore PUBLIC src)
target_link_libraries(vdcore PUBLIC Qt6::Core)
target_link_libraries(VDCalibrationQt PRIVATE vdcore)
if(MSVC)
    target_compile_options(vdcore PUBLIC /utf-8 /W4 /bigobj /permissive-)
    target_compile_definitions(vdcore PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(BUILD_TESTING)
    function(vd_test name)
        add_executable(test_${name} tests/${name}.cpp)
        target_link_libraries(test_${name} PRIVATE vdcore)
        add_test(NAME ${name} COMMAND test_${name})
        set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endfunction()
    vd_test(session)
    vd_test(recording)
    vd_test(recording_recovery)
    add_test(NAME smoke COMMAND VDCalibrationQt --smoke-test)
    set_tests_properties(smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()

find_package(Eigen3 3.4 QUIET NO_MODULE)
if(NOT Eigen3_FOUND)
    set(VD_EIGEN_DIR "${CMAKE_SOURCE_DIR}/build/deps/eigen-3.4.0" CACHE PATH "Local Eigen include directory")
    if(NOT EXISTS "${VD_EIGEN_DIR}/Eigen/Core")
        include(FetchContent)
        FetchContent_Declare(eigen_headers
            URL https://gitlab.com/libeigen/eigen/-/archive/3.4.0/eigen-3.4.0.tar.gz
            URL_HASH SHA256=8586084F71F9BDE545EE7FA6D00288B264A2B7AC3607B974E54D13E7162C1C72
            SOURCE_SUBDIR headers_only)
        FetchContent_MakeAvailable(eigen_headers)
        set(VD_EIGEN_DIR "${eigen_headers_SOURCE_DIR}")
    endif()
    add_library(Eigen3::Eigen INTERFACE IMPORTED)
    set_target_properties(Eigen3::Eigen PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${VD_EIGEN_DIR}")
endif()
target_link_libraries(vdcore PUBLIC Eigen3::Eigen)
target_sources(vdcore PRIVATE src/algo/Selection.cpp src/algo/Calibration.cpp)
target_sources(vdcore PRIVATE src/core/Report.cpp src/core/MagStride.cpp src/core/Feedback.cpp)
target_sources(vdcore PRIVATE src/core/Fixtures.cpp src/core/StreamFixtures.cpp)
add_executable(vdtool src/cli.cpp)
if(VD_OFFLINE_ONLY)
    target_compile_definitions(VDCalibrationQt PRIVATE VD_OFFLINE_ONLY)
    target_compile_definitions(vdtool PRIVATE VD_OFFLINE_ONLY)
else()
    add_executable(vdrecord src/record.cpp)
    target_link_libraries(vdrecord PRIVATE vdcore Qt6::SerialPort)
    add_executable(vdwritetest src/writetest.cpp)
    target_link_libraries(vdwritetest PRIVATE vdcore Qt6::SerialPort)
endif()
target_sources(vdcore PRIVATE src/protocol/Protocol.cpp src/algo/Motion.cpp)
target_sources(vdcore PRIVATE src/protocol/Parameters.cpp src/protocol/Probe.cpp)
target_sources(vdcore PRIVATE src/protocol/Device.cpp)
target_sources(vdcore PRIVATE src/algo/Diagnostics.cpp)
target_sources(vdcore PRIVATE src/core/Legacy.cpp)
target_link_libraries(vdcore PRIVATE Qt6::SerialPort)
target_link_libraries(vdcore PRIVATE Qt6::Network crypt32)
target_link_libraries(vdtool PRIVATE vdcore)
if(BUILD_TESTING)
    vd_test(fit)
    vd_test(compare)
    vd_test(mag_stride)
    vd_test(motion)
    vd_test(protocol)
    vd_test(parameters)
    vd_test(probe)
    vd_test(result_view)
    target_sources(test_result_view PRIVATE src/ui/ResultViewAdapter.cpp src/ui/Theme.cpp)
    target_link_libraries(test_result_view PRIVATE Qt6::Widgets Qt6::SerialPort)
    if(WIN32)
        find_program(VD_POWERSHELL NAMES pwsh powershell REQUIRED)
        add_test(NAME field_probe COMMAND "${VD_POWERSHELL}" -NoProfile -NonInteractive
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/field-probe.test.ps1")
    endif()
    vd_test(diagnostics)
    vd_test(feedback)
    vd_test(legacy)
    add_test(NAME fixture COMMAND vdtool fixture "${CMAKE_CURRENT_BINARY_DIR}/testdata")
    add_test(NAME replay COMMAND VDCalibrationQt --replay-test
        "${CMAKE_CURRENT_BINARY_DIR}/testdata/acc.vdr" "${CMAKE_CURRENT_BINARY_DIR}/ui-report")
    set(replay_tests replay)
    foreach(task IN ITEMS mag repairMag basic detectStatic detectDynamic repairAcc repairGyr static gyr24000 motor)
        list(APPEND replay_tests replay_${task})
        add_test(NAME replay_${task} COMMAND VDCalibrationQt --replay-test
            "${CMAKE_CURRENT_BINARY_DIR}/testdata/${task}.vdr"
            "${CMAKE_CURRENT_BINARY_DIR}/ui-report-${task}")
    endforeach()
    set_tests_properties(fixture PROPERTIES FIXTURES_SETUP record)
    set_tests_properties(${replay_tests} PROPERTIES FIXTURES_REQUIRED record
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    set_tests_properties(fixture ${replay_tests} PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()
