cmake_minimum_required(VERSION 3.16)
project(hailo_edge_ai LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTING "Build the test suite" OFF)
include(CTest)

find_package(Threads REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(OpenCV QUIET COMPONENTS core)
if(NOT OpenCV_FOUND)
    # Ubuntu 的 libopencv-core-dev 可独立使用，完整的 OpenCV 配置文件由 libopencv-dev 提供。
    find_path(OpenCV_INCLUDE_DIRS NAMES opencv2/core/mat.hpp PATH_SUFFIXES opencv4)
    find_library(OpenCV_LIBS NAMES opencv_core)
    if(NOT OpenCV_INCLUDE_DIRS OR NOT OpenCV_LIBS)
        message(FATAL_ERROR "OpenCV Core headers and library are required")
    endif()
endif()

add_library(vvision_core
    src/common/logger.cpp

    src/framework/graph.cpp
    src/framework/context.cpp
    src/framework/scheduler.cpp
    src/framework/pipeline.cpp

    src/executor/executor.cpp
    src/executor/executor_cpu.cpp
    src/executor/executor_gpu.cpp
    src/executor/executor_npu.cpp

    src/algorithm/algorithm.cpp
    src/algorithm/mock.cpp

    src/io/source.cpp
    src/io/sink.cpp
    src/io/console_sink.cpp

    src/workflow/mock_graph.cpp
    src/workflow/fifo_policy.cpp
)
target_include_directories(vvision_core PUBLIC include ${OpenCV_INCLUDE_DIRS})
target_link_libraries(vvision_core PUBLIC Threads::Threads spdlog::spdlog ${OpenCV_LIBS})

find_package(yaml-cpp CONFIG REQUIRED)
add_executable(pipeline_demo
    src/app/main.cpp
    src/app/config.cpp
)
target_link_libraries(pipeline_demo PRIVATE vvision_core yaml-cpp::yaml-cpp)

if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    add_subdirectory(tests)
endif()
