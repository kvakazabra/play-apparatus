#ifndef PLAY_APPARATUS_SRC_PROFILE_WINDOW_H_
#define PLAY_APPARATUS_SRC_PROFILE_WINDOW_H_

#include <windows.h>

#include <vector>

#include "include/cef_base.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_display_handler.h"
#include "include/cef_frame.h"
#include "include/cef_life_span_handler.h"
#include "include/cef_load_handler.h"

namespace play_apparatus {

class Launcher;

// Owns the native toolbar and handles CEF events for a profile and its popups.
class ProfileWindow final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefLoadHandler {
 public:
  ProfileWindow(Launcher& launcher, int id);

  static bool RegisterWindowClass(HINSTANCE instance);

  bool Open(HINSTANCE instance, const CefString& url);
  void Activate();
  void RefreshProfiles(const std::vector<int>& profiles);

  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }

  void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
  void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;
  void OnTitleChange(CefRefPtr<CefBrowser> browser,
                     const CefString& title) override;
  void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                   ErrorCode error, const CefString& error_text,
                   const CefString& failed_url) override;

 private:
  static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w_param,
                                     LPARAM l_param);

  bool CreateToolbar(HINSTANCE instance);
  bool CreateBrowser(const CefString& url);
  LRESULT HandleMessage(UINT message, WPARAM w_param, LPARAM l_param);
  void HandleCommand(WPARAM w_param, HWND sender);
  void OpenSelectedProfile();
  void ResizeBrowser();

  Launcher& launcher_;
  const int id_;
  HWND window_ = nullptr;
  HWND game_room_ = nullptr;
  HWND profile_picker_ = nullptr;
  HWND new_profile_ = nullptr;
  CefRefPtr<CefBrowser> browser_;

  IMPLEMENT_REFCOUNTING(ProfileWindow);
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_PROFILE_WINDOW_H_
