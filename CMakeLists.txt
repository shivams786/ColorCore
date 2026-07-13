cmake_minimum_required(VERSION 3.24)

project(
    ColorCore
    VERSION 0.1.0
    DESCRIPTION "CPU-first image and video color-grading desktop application"
    LANGUAGES CXX
)

option(COLORCORE_ENABLE_TESTS "Build ColorCore tests" ON)
option(COLORCORE_ENABLE_BENCHMARKS "Build ColorCore benchmarks" OFF)
option(COLORCORE_ENABLE_ASAN "Enable AddressSanitizer when supported" OFF)
option(COLORCORE_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer when supported" OFF)
option(COLORCORE_ENABLE_TSAN "Enable ThreadSanitizer when supported" OFF)
option(COLORCORE_ENABLE_LSAN "Enable LeakSanitizer when supported" OFF)
option(COLORCORE_ENABLE_CLANG_TIDY "Enable clang-tidy if available" OFF)
option(COLORCORE_ENABLE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(CompilerWarnings)
include(Sanitizers)
include(StaticAnalysis)
include(Dependencies)

colorcore_setup_clang_tidy()
colorcore_validate_sanitizers()
colorcore_find_dependencies()

find_path(COLORCORE_OPENCV_INCLUDE_DIR
    NAMES opencv2/core.hpp
    HINTS
        ${OpenCV_INCLUDE_DIRS}
    PATHS
        ${OpenCV_DIR}/../../..
    PATH_SUFFIXES
        include/opencv4
        opencv4
        include
)
if(NOT COLORCORE_OPENCV_INCLUDE_DIR)
    message(FATAL_ERROR "Could not locate OpenCV headers")
endif()
set(COLORCORE_OPENCV_LIBRARIES
    opencv_core
    opencv_imgcodecs
    opencv_imgproc
)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(COLORCORE_FFMPEG QUIET IMPORTED_TARGET
        libavformat
        libavcodec
        libavutil
        libswscale
    )
endif()

if(TARGET PkgConfig::COLORCORE_FFMPEG)
    set(COLORCORE_FFMPEG_LIBRARIES PkgConfig::COLORCORE_FFMPEG)
    set(COLORCORE_FFMPEG_INCLUDE_DIRS ${COLORCORE_FFMPEG_INCLUDE_DIRS})
else()
    find_path(COLORCORE_FFMPEG_INCLUDE_DIR
        NAMES libavformat/avformat.h
        PATHS
            ${OpenCV_DIR}/../../..
        PATH_SUFFIXES
            include
    )
    find_library(COLORCORE_AVFORMAT_LIBRARY NAMES avformat PATHS ${OpenCV_DIR}/../../../lib)
    find_library(COLORCORE_AVCODEC_LIBRARY NAMES avcodec PATHS ${OpenCV_DIR}/../../../lib)
    find_library(COLORCORE_AVUTIL_LIBRARY NAMES avutil PATHS ${OpenCV_DIR}/../../../lib)
    find_library(COLORCORE_SWSCALE_LIBRARY NAMES swscale PATHS ${OpenCV_DIR}/../../../lib)

    if(NOT COLORCORE_FFMPEG_INCLUDE_DIR
        OR NOT COLORCORE_AVFORMAT_LIBRARY
        OR NOT COLORCORE_AVCODEC_LIBRARY
        OR NOT COLORCORE_AVUTIL_LIBRARY
        OR NOT COLORCORE_SWSCALE_LIBRARY)
        message(FATAL_ERROR "Could not locate FFmpeg libraries and headers")
    endif()

    set(COLORCORE_FFMPEG_INCLUDE_DIRS ${COLORCORE_FFMPEG_INCLUDE_DIR})
    set(COLORCORE_FFMPEG_LIBRARIES
        ${COLORCORE_AVFORMAT_LIBRARY}
        ${COLORCORE_AVCODEC_LIBRARY}
        ${COLORCORE_AVUTIL_LIBRARY}
        ${COLORCORE_SWSCALE_LIBRARY}
    )
endif()

add_library(colorcore_core
    src/core/Error.cpp
)
add_library(ColorCore::core ALIAS colorcore_core)
target_include_directories(colorcore_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
colorcore_enable_warnings(colorcore_core)
colorcore_enable_sanitizers(colorcore_core)

add_library(colorcore_diagnostics
    src/diagnostics/CpuFeatures.cpp
    src/diagnostics/HardwareInfo.cpp
    src/diagnostics/Logger.cpp
)
add_library(ColorCore::diagnostics ALIAS colorcore_diagnostics)
target_include_directories(colorcore_diagnostics
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_include_directories(colorcore_diagnostics
    SYSTEM PRIVATE
        ${COLORCORE_OPENCV_INCLUDE_DIR}
        ${COLORCORE_FFMPEG_INCLUDE_DIRS}
)
target_link_libraries(colorcore_diagnostics
    PRIVATE
        ${COLORCORE_FFMPEG_LIBRARIES}
)
colorcore_enable_warnings(colorcore_diagnostics)
colorcore_enable_sanitizers(colorcore_diagnostics)

add_library(colorcore_threading
    src/threading/ThreadPool.cpp
    src/threading/Tile.cpp
)
add_library(ColorCore::threading ALIAS colorcore_threading)
target_include_directories(colorcore_threading
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(colorcore_threading
    PUBLIC
        ColorCore::core
)
colorcore_enable_warnings(colorcore_threading)
colorcore_enable_sanitizers(colorcore_threading)

add_library(colorcore_media
    src/media/ImageLoader.cpp
    src/media/ProxyManager.cpp
    src/media/VideoPlaybackSession.cpp
    src/media/VideoTypes.cpp
)
add_library(ColorCore::media ALIAS colorcore_media)
target_include_directories(colorcore_media
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_include_directories(colorcore_media
    SYSTEM PRIVATE
        ${COLORCORE_OPENCV_INCLUDE_DIR}
        ${COLORCORE_FFMPEG_INCLUDE_DIRS}
)
target_link_libraries(colorcore_media
    PUBLIC
        ColorCore::core
    PRIVATE
        ColorCore::threading
        ${COLORCORE_FFMPEG_LIBRARIES}
        ${COLORCORE_OPENCV_LIBRARIES}
)
colorcore_enable_warnings(colorcore_media)
colorcore_enable_sanitizers(colorcore_media)

add_library(colorcore_processing
    src/processing/ColorConversion.cpp
    src/processing/Curve.cpp
    src/processing/CurveHistory.cpp
    src/processing/Frame.cpp
    src/processing/Lut.cpp
    src/processing/MultithreadedProcessor.cpp
    src/processing/ProcessingGraph.cpp
    src/processing/ProcessingParameters.cpp
    src/processing/ProcessingWorkspace.cpp
    src/processing/ScalarOperations.cpp
    src/processing/SimdProcessor.cpp
    src/processing/SimdProcessorAVX2.cpp
    src/processing/SimdProcessorSSE41.cpp
)
add_library(ColorCore::processing ALIAS colorcore_processing)
target_include_directories(colorcore_processing
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/processing
)
target_link_libraries(colorcore_processing
    PUBLIC
        ColorCore::core
        ColorCore::media
        ColorCore::threading
)
colorcore_enable_warnings(colorcore_processing)
colorcore_enable_sanitizers(colorcore_processing)

if(MSVC)
    set_source_files_properties(src/processing/SimdProcessorAVX2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
else()
    set_source_files_properties(src/processing/SimdProcessorSSE41.cpp PROPERTIES COMPILE_OPTIONS "-msse4.1")
    set_source_files_properties(src/processing/SimdProcessorAVX2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2")
endif()

add_library(colorcore_memory
    src/memory/FramePool.cpp
)
add_library(ColorCore::memory ALIAS colorcore_memory)
target_include_directories(colorcore_memory
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(colorcore_memory
    PUBLIC
        ColorCore::core
        ColorCore::processing
)
colorcore_enable_warnings(colorcore_memory)
colorcore_enable_sanitizers(colorcore_memory)

add_library(colorcore_scopes
    src/scopes/ScopeAnalyzer.cpp
)
add_library(ColorCore::scopes ALIAS colorcore_scopes)
target_include_directories(colorcore_scopes
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(colorcore_scopes
    PUBLIC
        ColorCore::core
        ColorCore::processing
        ColorCore::threading
)
colorcore_enable_warnings(colorcore_scopes)
colorcore_enable_sanitizers(colorcore_scopes)

add_library(colorcore_export
    src/export/ExportManager.cpp
)
add_library(ColorCore::export ALIAS colorcore_export)
target_include_directories(colorcore_export
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_include_directories(colorcore_export
    SYSTEM PRIVATE
        ${COLORCORE_OPENCV_INCLUDE_DIR}
        ${COLORCORE_FFMPEG_INCLUDE_DIRS}
)
target_link_libraries(colorcore_export
    PUBLIC
        ColorCore::core
        ColorCore::media
        ColorCore::processing
    PRIVATE
        ${COLORCORE_FFMPEG_LIBRARIES}
        ${COLORCORE_OPENCV_LIBRARIES}
)
colorcore_enable_warnings(colorcore_export)
colorcore_enable_sanitizers(colorcore_export)

add_executable(colorcore_desktop
    apps/desktop/CurveEditorWidget.cpp
    apps/desktop/CurveEditorWidget.hpp
    apps/desktop/main.cpp
    apps/desktop/MainWindow.cpp
    apps/desktop/MainWindow.hpp
    apps/desktop/PreviewWidget.cpp
    apps/desktop/PreviewWidget.hpp
    apps/desktop/ScopePanelWidget.cpp
    apps/desktop/ScopePanelWidget.hpp
)
target_include_directories(colorcore_desktop
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/apps/desktop
)
target_link_libraries(colorcore_desktop
    PRIVATE
        Qt6::Widgets
        ColorCore::core
        ColorCore::diagnostics
        ColorCore::media
        ColorCore::processing
        ColorCore::memory
        ColorCore::scopes
        ColorCore::export
)
if(WIN32)
    target_compile_definitions(colorcore_desktop PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
colorcore_enable_warnings(colorcore_desktop)
colorcore_enable_sanitizers(colorcore_desktop)

include(CTest)
if(COLORCORE_ENABLE_TESTS AND BUILD_TESTING)
    add_executable(colorcore_media_tests
        tests/unit/ImageLoaderTests.cpp
        tests/unit/ProxyTests.cpp
        tests/unit/VideoTests.cpp
    )
    target_include_directories(colorcore_media_tests
        SYSTEM PRIVATE
            ${COLORCORE_OPENCV_INCLUDE_DIR}
            ${COLORCORE_FFMPEG_INCLUDE_DIRS}
    )
    target_link_libraries(colorcore_media_tests
        PRIVATE
            GTest::gtest_main
            ColorCore::media
            ${COLORCORE_FFMPEG_LIBRARIES}
            ${COLORCORE_OPENCV_LIBRARIES}
    )
    colorcore_enable_warnings(colorcore_media_tests)
    colorcore_enable_sanitizers(colorcore_media_tests)

    add_test(NAME colorcore_media_tests COMMAND colorcore_media_tests)

    add_executable(colorcore_processing_tests
        tests/unit/CurveTests.cpp
        tests/unit/LutTests.cpp
        tests/unit/ProcessingTests.cpp
        tests/unit/ScopeTests.cpp
        tests/unit/SimdTests.cpp
    )
    target_link_libraries(colorcore_processing_tests
        PRIVATE
            GTest::gtest_main
            ColorCore::processing
            ColorCore::diagnostics
            ColorCore::scopes
    )
    colorcore_enable_warnings(colorcore_processing_tests)
    colorcore_enable_sanitizers(colorcore_processing_tests)

    add_test(NAME colorcore_processing_tests COMMAND colorcore_processing_tests)

    add_executable(colorcore_memory_tests
        tests/unit/FramePoolTests.cpp
    )
    target_link_libraries(colorcore_memory_tests
        PRIVATE
            GTest::gtest_main
            ColorCore::memory
    )
    colorcore_enable_warnings(colorcore_memory_tests)
    colorcore_enable_sanitizers(colorcore_memory_tests)

    add_test(NAME colorcore_memory_tests COMMAND colorcore_memory_tests)

    add_executable(colorcore_threading_tests
        tests/concurrency/BoundedQueueTests.cpp
        tests/concurrency/ThreadPoolTests.cpp
        tests/unit/TileTests.cpp
    )
    target_link_libraries(colorcore_threading_tests
        PRIVATE
            GTest::gtest_main
            ColorCore::threading
    )
    colorcore_enable_warnings(colorcore_threading_tests)
    colorcore_enable_sanitizers(colorcore_threading_tests)

    add_test(NAME colorcore_threading_tests COMMAND colorcore_threading_tests)

    add_executable(colorcore_diagnostics_tests
        tests/unit/DiagnosticsTests.cpp
    )
    target_link_libraries(colorcore_diagnostics_tests
        PRIVATE
            GTest::gtest_main
            ColorCore::diagnostics
    )
    colorcore_enable_warnings(colorcore_diagnostics_tests)
    colorcore_enable_sanitizers(colorcore_diagnostics_tests)

    add_test(NAME colorcore_diagnostics_tests COMMAND colorcore_diagnostics_tests)

    add_executable(colorcore_export_tests
        tests/unit/ExportTests.cpp
    )
    target_include_directories(colorcore_export_tests
        SYSTEM PRIVATE
            ${COLORCORE_OPENCV_INCLUDE_DIR}
            ${COLORCORE_FFMPEG_INCLUDE_DIRS}
    )
    target_link_libraries(colorcore_export_tests
        PRIVATE
            GTest::gtest_main
            ColorCore::export
            ${COLORCORE_FFMPEG_LIBRARIES}
            ${COLORCORE_OPENCV_LIBRARIES}
    )
    colorcore_enable_warnings(colorcore_export_tests)
    colorcore_enable_sanitizers(colorcore_export_tests)

    add_test(NAME colorcore_export_tests COMMAND colorcore_export_tests)

    add_executable(colorcore_stress_tests
        tests/stress/StressTests.cpp
    )
    target_include_directories(colorcore_stress_tests
        SYSTEM PRIVATE
            ${COLORCORE_FFMPEG_INCLUDE_DIRS}
    )
    target_link_libraries(colorcore_stress_tests
        PRIVATE
            GTest::gtest_main
            ColorCore::export
            ColorCore::media
            ColorCore::memory
            ColorCore::processing
            ${COLORCORE_FFMPEG_LIBRARIES}
    )
    colorcore_enable_warnings(colorcore_stress_tests)
    colorcore_enable_sanitizers(colorcore_stress_tests)

    add_test(NAME colorcore_stress_tests COMMAND colorcore_stress_tests)

endif()

if(COLORCORE_ENABLE_BENCHMARKS)
    add_executable(colorcore_processing_benchmarks
        benchmarks/ProcessingBenchmarks.cpp
    )
    target_link_libraries(colorcore_processing_benchmarks
        PRIVATE
            ColorCore::processing
            ColorCore::diagnostics
            ColorCore::scopes
    )
    colorcore_enable_warnings(colorcore_processing_benchmarks)
    colorcore_enable_sanitizers(colorcore_processing_benchmarks)
endif()
