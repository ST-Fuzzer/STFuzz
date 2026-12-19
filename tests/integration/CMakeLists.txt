add_executable(integration_test
 AdaptorDeviceManagerInt.cpp
 MainControllerInt.cpp
 AdaptorFeedbackManagerInt.cpp
 )
target_link_libraries(integration_test PRIVATE stfuzz_test_main)
target_link_libraries(integration_test PRIVATE stfuzz_core stfuzz_main_controller stfuzz_feedback_manager stfuzz_adaptor)
gtest_discover_tests(integration_test PROPERTIES LABELS integration)

add_executable(gui_integration_test
  GuiAdapterInt.cpp
)
target_link_libraries(gui_integration_test PRIVATE
  stfuzz_gui_test_main
  stfuzz_core
  stfuzz_main_controller
  stfuzz_gui
)
gtest_discover_tests(gui_integration_test PROPERTIES LABELS integration)