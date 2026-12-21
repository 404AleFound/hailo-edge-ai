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
