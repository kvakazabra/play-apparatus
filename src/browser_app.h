#ifndef PLAY_APPARATUS_SRC_BROWSER_APP_H_
#define PLAY_APPARATUS_SRC_BROWSER_APP_H_

#include <filesystem>

#include "include/cef_app.h"
#include "include/cef_base.h"
#include "include/cef_browser_process_handler.h"
#include "include/cef_command_line.h"

namespace play_apparatus {

class Launcher;

// Supplies the browser process settings and starts the launcher when CEF is
// ready.
class BrowserApp final : public CefApp, public CefBrowserProcessHandler {
 public:
  BrowserApp(Launcher& launcher, std::filesystem::path flash_dll);

  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override;
  void OnBeforeCommandLineProcessing(
      const CefString& process_type,
      CefRefPtr<CefCommandLine> command_line) override;
  void OnContextInitialized() override;

 private:
  Launcher& launcher_;
  std::filesystem::path flash_dll_;

  IMPLEMENT_REFCOUNTING(BrowserApp);
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_BROWSER_APP_H_
