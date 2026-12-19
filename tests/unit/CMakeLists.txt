add_executable(unit_test SerDesUnit.cpp
  DeviceManagerUnit.cpp
  InjectorConfigUnit.cpp
  InjectorControllerUnit.cpp
  InjectorStm32WbSerialLinkUnit.cpp
  CampaignManagerUnit.cpp
  InjectorFeedbackManagerUnit.cpp
  MainControllerUnit.cpp
)
target_link_libraries(unit_test PRIVATE stfuzz_test_main)
target_link_libraries(unit_test PRIVATE stfuzz_utils
  stfuzz_adaptor 
  stfuzz_core 
  stfuzz_campaign 
  stfuzz_main_controller 
  stfuzz_feedback_manager
)
gtest_discover_tests(unit_test PROPERTIES LABELS unit)

add_executable(gui_unit_test WindowControllerUnit.cpp 
  RunNameAndPathWindowUnit.cpp
  StartWindowUnit.cpp
  PacketsConfigWindowUnit.cpp
  DevicesWindowUnit.cpp
  PreviewRunWindowUnit.cpp
  MainWindowUnit.cpp
  GuiAdapterUnit.cpp
  )
target_link_libraries(gui_unit_test PRIVATE stfuzz_gui_test_main)
target_link_libraries(gui_unit_test PRIVATE stfuzz_utils stfuzz_gui)
gtest_discover_tests(gui_unit_test PROPERTIES LABELS unit)