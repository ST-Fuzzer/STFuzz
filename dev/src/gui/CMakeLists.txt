add_library(stfuzz_gui STATIC
  FramedDialog.cpp
  PacketsConfigWindow.cpp
  ${STFUZZ_INC}/gui/FramedDialog.hpp
  ${STFUZZ_INC}/gui/PacketsConfigWindow.hpp
  ${STFUZZ_INC}/gui/gui_placeholder.hpp
)
target_include_directories(stfuzz_gui PUBLIC ${STFUZZ_INC})
target_link_libraries(stfuzz_gui PUBLIC stfuzz_core Qt6::Widgets)