#include "app/Application.hpp"
#include "utils/ErrorCode.hpp"

int main() {
  stfuzz::app::Application app;

  stfuzz::utils::ErrorCode status = app.Initialize();
  if (!stfuzz::utils::IsOk(status)) {
    return static_cast<int>(status);
  }

  status = app.Run();
  app.Shutdown();

  return static_cast<int>(status);
}
