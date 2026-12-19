add_executable(regression_test InjectorRegression.cpp)

target_link_libraries(regression_test PRIVATE
  GTest::gtest_main
  stfuzz_core
  stfuzz_main_controller
)

configure_file(corpus/frames.txt frames.txt COPYONLY)

gtest_discover_tests(regression_test
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  PROPERTIES
    LABELS regression
    TIMEOUT 900
    RUN_SERIAL TRUE
)