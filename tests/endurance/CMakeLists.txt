add_executable(endurance_test BackendEndurance.cpp)

target_link_libraries(endurance_test PRIVATE
  GTest::gtest_main
  stfuzz_core
  stfuzz_main_controller
)

if(WIN32)
  target_link_libraries(endurance_test PRIVATE psapi)
endif()

gtest_discover_tests(endurance_test PROPERTIES
  LABELS endurance
  TIMEOUT 900
  RUN_SERIAL TRUE
)