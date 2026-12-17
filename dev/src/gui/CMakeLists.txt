add_library(stfuzz_gui STATIC
  FramedDialog.cpp
  GuiStyle.cpp
  MainWindow.cpp
  StartWindow.cpp
  WindowController.cpp
  RunNameAndPathWindow.cpp
  DevicesWindow.cpp
  PacketsConfigWindow.cpp
  PreviewRunWindow.cpp
  MainControllerAdapter.cpp
  ${STFUZZ_INC}/gui/RunNameAndPathWindow.hpp
  ${STFUZZ_INC}/gui/DevicesWindow.hpp
  ${STFUZZ_INC}/gui/PacketsConfigWindow.hpp
  ${STFUZZ_INC}/gui/PreviewRunWindow.hpp
  ${STFUZZ_INC}/gui/FramedDialog.hpp
  ${STFUZZ_INC}/gui/GuiStyle.hpp
  ${STFUZZ_INC}/gui/MainWindow.hpp
  ${STFUZZ_INC}/gui/MainControllerAdapter.hpp
  ${STFUZZ_INC}/gui/StartWindow.hpp
  ${STFUZZ_INC}/gui/WindowController.hpp
)
target_include_directories(stfuzz_gui PUBLIC ${STFUZZ_INC})
target_link_libraries(stfuzz_gui PUBLIC stfuzz_core stfuzz_main_controller Qt6::Widgets)
