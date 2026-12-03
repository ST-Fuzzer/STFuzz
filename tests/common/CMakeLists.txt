add_library(stfuzz_test_main STATIC test_main.cpp)
add_library(stfuzz_gui_test_main STATIC gui_test_main.cpp)
target_link_libraries(stfuzz_test_main PUBLIC
  Qt6::Core Qt6::Test GTest::gtest GTest::gmock)
target_link_libraries(stfuzz_gui_test_main PUBLIC
  Qt6::Widgets Qt6::Test GTest::gtest GTest::gmock)
