#include "browser_app.h"

#include <filesystem>
#include <utility>

#include "include/cef_command_line.h"
#include "launcher.h"

namespace play_apparatus {

BrowserApp::BrowserApp(Launcher& launcher, std::filesystem::path flash_dll)
    : launcher_(launcher), flash_dll_(std::move(flash_dll)) {}

CefRefPtr<CefBrowserProcessHandler> BrowserApp::GetBrowserProcessHandler() {
  return this;
}

void BrowserApp::OnBeforeCommandLineProcessing(
    const CefString& process_type, CefRefPtr<CefCommandLine> command_line) {
  if (!process_type.empty()) {
    return;
  }

  command_line->AppendSwitchWithValue("ppapi-flash-path", flash_dll_.wstring());
  command_line->AppendSwitchWithValue("ppapi-flash-version", "32.0.0.223");
  // Chromium 87 considers the pinned Pepper Flash version out of date.
  command_line->AppendSwitch("allow-outdated-plugins");
  command_line->AppendSwitchWithValue("override-plugin-power-saver-for-testing",
                                      "never");
}

void BrowserApp::OnContextInitialized() { launcher_.Start(); }

}  // namespace play_apparatus
