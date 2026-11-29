#ifndef PLAY_APPARATUS_SRC_PROFILE_WINDOW_H_
#define PLAY_APPARATUS_SRC_PROFILE_WINDOW_H_

#include <windows.h>

#include <string>
#include <string_view>
#include <vector>

#include "include/cef_base.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_display_handler.h"
#include "include/cef_focus_handler.h"
#include "include/cef_frame.h"
#include "include/cef_life_span_handler.h"
#include "include/cef_load_handler.h"
#include "include/cef_request_handler.h"

namespace play_apparatus {

class Launcher;
struct Profile;

// Hosts the browser and handles CEF events for a profile and its popups.
class ProfileWindow final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefFocusHandler,
                            public CefLoadHandler,
                            public CefRequestHandler {
 public:
  ProfileWindow(Launcher& launcher, const Profile& profile);

  static bool RegisterWindowClass(HINSTANCE instance);

  bool Open(HINSTANCE instance, const CefString& url);
  void Activate();
  void Close();
  void SetProfileName(std::wstring_view name);
  bool is_closing() const { return closing_; }

  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefFocusHandler> GetFocusHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
  CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }

  bool OnBeforeBrowse(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                      CefRefPtr<CefRequest> request, bool user_gesture,
                      bool is_redirect) override;

  void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
  void OnGotFocus(CefRefPtr<CefBrowser> browser) override;
  bool DoClose(CefRefPtr<CefBrowser> browser) override;
  void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;
  void OnTitleChange(CefRefPtr<CefBrowser> browser,
                     const CefString& title) override;
  void OnLoadError(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                   ErrorCode error, const CefString& error_text,
                   const CefString& failed_url) override;

 private:
  static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w_param,
                                     LPARAM l_param);

  bool CreateBrowser(const CefString& url);
  LRESULT HandleMessage(UINT message, WPARAM w_param, LPARAM l_param);
  void ResizeBrowser();
  void ClosePopups();
  void UpdateCaption();

  Launcher& launcher_;
  const int id_;
  std::wstring profile_name_;
  std::wstring page_title_;
  HWND window_ = nullptr;
  CefRefPtr<CefBrowser> browser_;
  std::vector<CefRefPtr<CefBrowser>> popups_;
  bool closing_ = false;

  IMPLEMENT_REFCOUNTING(ProfileWindow);
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_PROFILE_WINDOW_H_
