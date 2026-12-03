add_executable(unit_test SerDesUnit.cpp
  DeviceManagerUnit.cpp
  InjectorConfigUnit.cpp
  InjectorControllerUnit.cpp
  InjectorStm32WbSerialLinkUnit.cpp
)
target_link_libraries(unit_test PRIVATE stfuzz_test_main)
target_link_libraries(unit_test PRIVATE stfuzz_utils stfuzz_adaptor stfuzz_core)
gtest_discover_tests(unit_test PROPERTIES LABELS unit)
