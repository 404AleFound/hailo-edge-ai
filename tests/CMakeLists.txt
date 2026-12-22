add_executable(pipeline_test pipeline_test.cpp)
target_link_libraries(pipeline_test PRIVATE vvision_core)
add_test(NAME pipeline_lifecycle COMMAND pipeline_test)
set_tests_properties(pipeline_lifecycle PROPERTIES TIMEOUT 10)

add_executable(context_test context_test.cpp)
target_link_libraries(context_test PRIVATE vvision_core)
add_test(NAME context_lifecycle COMMAND context_test)
set_tests_properties(context_lifecycle PROPERTIES TIMEOUT 10)

add_executable(scheduler_test scheduler_test.cpp)
target_link_libraries(scheduler_test PRIVATE vvision_core)
add_test(NAME scheduler_dispatch COMMAND scheduler_test)
set_tests_properties(scheduler_dispatch PROPERTIES TIMEOUT 10)

add_executable(executor_test executor_test.cpp)
target_link_libraries(executor_test PRIVATE vvision_core)
add_test(NAME executor_dispatch COMMAND executor_test)
set_tests_properties(executor_dispatch PROPERTIES TIMEOUT 10)

# 显式给出单输入 RGB 模型的路径时才启用真机测试。
if(TARGET vvision_hailo)
    set(VVISION_TEST_HEF "" CACHE FILEPATH "RGB HEF for the Hailo hardware test")
    if(VVISION_TEST_HEF)
        add_executable(hailo_backend_test hailo_backend_test.cpp)
        target_link_libraries(hailo_backend_test PRIVATE vvision_hailo)
        add_test(NAME hailo_shared_backend COMMAND hailo_backend_test "${VVISION_TEST_HEF}")
        set_tests_properties(hailo_shared_backend PROPERTIES TIMEOUT 45)
    endif()
endif()

add_executable(mock_pipeline mock_pipeline.cpp)
target_link_libraries(mock_pipeline PRIVATE vvision_core)
add_test(NAME mock_pipeline_smoke COMMAND mock_pipeline --smoke)
add_test(NAME mock_pipeline_errors COMMAND mock_pipeline --errors)
add_test(NAME mock_pipeline_cancel COMMAND mock_pipeline --cancel)
add_test(NAME mock_pipeline_order COMMAND mock_pipeline --order)
set_tests_properties(mock_pipeline_smoke mock_pipeline_errors mock_pipeline_cancel
                     mock_pipeline_order PROPERTIES TIMEOUT 10)
