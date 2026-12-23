cmake_minimum_required(VERSION 3.16)
project(hailo_edge_ai LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

find_package(Threads REQUIRED)
find_package(OpenCV REQUIRED COMPONENTS core)

add_library(vvision_core
    src/framework/graph.cpp
    src/framework/context.cpp
    src/framework/scheduler.cpp
    src/framework/pipeline.cpp

    src/executor/executor.cpp
    src/executor/executor_cpu.cpp
    src/executor/executor_npu.cpp
    src/executor/executor_gpu.cpp

    src/algorithm/ialgorithm.cpp
    src/algorithm/mock.cpp

    src/io/isource.cpp
    src/io/isink.cpp
    src/io/sink_console.cpp

    src/workflow/graph_vehicle.cpp
    src/workflow/scheduler_fifo.cpp
)
target_include_directories(vvision_core PUBLIC include ${OpenCV_INCLUDE_DIRS})
target_link_libraries(vvision_core PUBLIC Threads::Threads ${OpenCV_LIBS})

# HailoRT 可选。纯 Mock 流水线和核心库均不依赖 NPU 运行时。
find_package(HailoRT CONFIG QUIET)
if(TARGET HailoRT::libhailort)
    add_library(vvision_hailo
        src/inference/hailo_backend.cpp
        src/inference/hailo_infer.cpp
    )
    target_link_libraries(vvision_hailo PUBLIC vvision_core PRIVATE HailoRT::libhailort)
endif()

find_package(yaml-cpp CONFIG REQUIRED)
add_executable(pipeline_demo
    src/main.cpp
    src/demo_config.cpp
)
target_link_libraries(pipeline_demo PRIVATE vvision_core yaml-cpp::yaml-cpp)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/profiler.cpp")
    add_library(vvision_profiler
        src/profiler.cpp
        src/system_monitor.cpp
        src/linux_sampler.cpp
    )
    target_include_directories(vvision_profiler PUBLIC include)
    target_link_libraries(vvision_profiler PUBLIC Threads::Threads)
endif()

if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    add_subdirectory(tests)
endif()
