add_library(stfuzz_app STATIC
  ${STFUZZ_INC}/app/Application.hpp
  Application.cpp
)
target_include_directories(stfuzz_app PUBLIC ${STFUZZ_INC})
target_link_libraries(stfuzz_app
  PUBLIC
    stfuzz_core
    stfuzz_utils
  PRIVATE
    stfuzz_gui
    stfuzz_main_controller
)

add_executable(stfuzz main.cpp)
target_link_libraries(stfuzz PRIVATE stfuzz_app)