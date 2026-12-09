add_executable(unit_test
  utils/SerDesUnit.cpp
  core/device_manager/DeviceManagerUnit.cpp
  core/device_manager/InjectorStm32WbSerialLinkUnit.cpp
  core/adaptor/injector/InjectorConfigUnit.cpp
  core/adaptor/injector/InjectorControllerUnit.cpp
)
target_link_libraries(unit_test PRIVATE stfuzz_test_main)
target_link_libraries(unit_test PRIVATE stfuzz_utils stfuzz_adaptor stfuzz_core)
gtest_discover_tests(unit_test PROPERTIES LABELS unit)

add_executable(gui_unit_test
  gui/WindowControllerUnit.cpp
  gui/RunNameAndPathWindowUnit.cpp
  gui/StartWindowUnit.cpp
  gui/PacketsConfigWindowUnit.cpp
  gui/DevicesWindowUnit.cpp
  gui/PreviewRunWindowUnit.cpp
  gui/MainWindowUnit.cpp
)
target_link_libraries(gui_unit_test PRIVATE stfuzz_gui_test_main)
target_link_libraries(gui_unit_test PRIVATE stfuzz_utils stfuzz_gui)
gtest_discover_tests(gui_unit_test PROPERTIES LABELS unit)
