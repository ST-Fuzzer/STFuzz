add_executable(unit_test SerDesUnit.cpp)
target_link_libraries(unit_test PRIVATE stfuzz_test_main)
target_link_libraries(unit_test PRIVATE stfuzz_utils stfuzz_adaptor stfuzz_core)
gtest_discover_tests(unit_test PROPERTIES LABELS unit)

add_executable(gui_unit_test WindowControllerUnit.cpp 
  RunNameAndPathWindowUnit.cpp
  StartWindowUnit.cpp
  PacketsConfigWindowUnit.cpp
  DevicesWindowUnit.cpp
  PreviewRunWindowUnit.cpp
  MainWindowUnit.cpp
  )
target_link_libraries(gui_unit_test PRIVATE stfuzz_gui_test_main)
target_link_libraries(gui_unit_test PRIVATE stfuzz_utils stfuzz_gui)
gtest_discover_tests(gui_unit_test PROPERTIES LABELS unit)

if(WIN32 AND MINGW)
  get_filename_component(_cxx_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
  foreach(_dll libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
    if(EXISTS "${_cxx_bin_dir}/${_dll}")
      add_custom_command(TARGET gui_unit_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${_cxx_bin_dir}/${_dll}"
          "$<TARGET_FILE_DIR:gui_unit_test>/"
      )
    endif()
  endforeach()
endif()