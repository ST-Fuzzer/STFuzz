add_executable(smoke_test smoke_placeholder.cpp)
target_link_libraries(smoke_test PRIVATE stfuzz_test_main)
gtest_discover_tests(smoke_test PROPERTIES LABELS smoke)

add_executable(gui_smoke_test GuiSmoke.cpp)
target_link_libraries(gui_smoke_test PRIVATE stfuzz_gui_test_main)
target_link_libraries(gui_smoke_test PRIVATE stfuzz_utils stfuzz_gui)
gtest_discover_tests(gui_smoke_test PROPERTIES LABELS smoke)

if(WIN32 AND MINGW)
  get_filename_component(_cxx_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
  foreach(_dll libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
    if(EXISTS "${_cxx_bin_dir}/${_dll}")
      add_custom_command(TARGET gui_smoke_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${_cxx_bin_dir}/${_dll}"
          "$<TARGET_FILE_DIR:gui_smoke_test>/"
      )
    endif()
  endforeach()
endif()