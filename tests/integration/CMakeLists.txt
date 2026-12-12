add_executable(integration_test
  integration_placeholder.cpp
  MainControllerInt.cpp
)
target_link_libraries(integration_test PRIVATE
  stfuzz_gui_test_main
  stfuzz_main_controller
  stfuzz_core
  stfuzz_utils
)
gtest_discover_tests(integration_test PROPERTIES LABELS integration)
