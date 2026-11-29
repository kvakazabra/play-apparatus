#include <windows.h>

#include "include/cef_app.h"
#include "include/cef_sandbox_win.h"
#include "launcher.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
  CefEnableHighDPISupport();

  void* sandbox_info = nullptr;
#if defined(CEF_USE_SANDBOX)
  CefScopedSandboxInfo sandbox;
  sandbox_info = sandbox.sandbox_info();
#endif

  const CefMainArgs arguments(instance);
  const int subprocess_result =
      CefExecuteProcess(arguments, nullptr, sandbox_info);
  if (subprocess_result >= 0) {
    return subprocess_result;
  }

  return play_apparatus::Launcher::Run(arguments, sandbox_info);
}
