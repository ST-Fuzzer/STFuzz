#include <gtest/gtest.h>

#include "gui/DevicesWindow.hpp"
#include "gui/MainWindow.hpp"
#include "gui/PacketsConfigWindow.hpp"
#include "gui/PreviewRunWindow.hpp"
#include "gui/RunNameAndPathWindow.hpp"
#include "gui/StartWindow.hpp"
#include "gui/WindowController.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz::gui {
namespace {

using devices_window::DevicesWindow;
using main_window::MainWindow;
using packets_config_window::PacketsConfigWindow;
using preview_run_window::PreviewRunWindow;
using run_name_and_path_window::RunNameAndPathWindow;
using start_window::StartWindow;
using utils::ErrorCode;
using window_controller::WindowController;

TEST(GuiSmokeTest, AllWindowsInstantiateShowAndClose) {
  MainWindow main_win;
  StartWindow start_win;
  RunNameAndPathWindow run_name_win;
  DevicesWindow devices_win;
  PacketsConfigWindow packets_win;
  PreviewRunWindow preview_win;

  main_win.show();
  EXPECT_TRUE(main_win.isVisible());
  EXPECT_TRUE(main_win.close());

  start_win.show();
  EXPECT_TRUE(start_win.isVisible());
  EXPECT_TRUE(start_win.close());

  run_name_win.show();
  EXPECT_TRUE(run_name_win.isVisible());
  EXPECT_TRUE(run_name_win.close());

  devices_win.show();
  EXPECT_TRUE(devices_win.isVisible());
  EXPECT_TRUE(devices_win.close());

  packets_win.show();
  EXPECT_TRUE(packets_win.isVisible());
  EXPECT_TRUE(packets_win.close());

  preview_win.show();
  EXPECT_TRUE(preview_win.isVisible());
  EXPECT_TRUE(preview_win.close());
}  // NOLINT(clang-analyzer-cplusplus.NewDelete)

TEST(GuiSmokeTest, ControllerOpensAllDialogsCleanly) {
  MainWindow main_win;
  WindowController controller(&main_win);

  EXPECT_EQ(controller.OpenMainWindow(), ErrorCode::kOk);
  EXPECT_EQ(controller.OpenStartWindow(), ErrorCode::kOk);
  EXPECT_EQ(controller.OpenRunNameAndPathWindow(), ErrorCode::kOk);
  EXPECT_EQ(controller.OpenDevicesWindow(), ErrorCode::kOk);
  EXPECT_EQ(controller.OpenPacketsConfigWindow(), ErrorCode::kOk);
  EXPECT_EQ(controller.OpenPreviewWindow(), ErrorCode::kOk);
  EXPECT_EQ(controller.OpenMainWindow(), ErrorCode::kOk);
  EXPECT_TRUE(main_win.close());
}

}  // namespace
}  // namespace stfuzz::gui
