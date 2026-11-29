#include "profile_window.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app_constants.h"
#include "flash_request_context_handler.h"
#include "include/cef_browser.h"
#include "include/cef_frame.h"
#include "include/cef_request_context.h"
#include "launcher.h"
#include "profile_store.h"

namespace play_apparatus {
namespace {

constexpr wchar_t kWindowClass[] = L"PlayApparatus.ProfileWindow";
constexpr int kToolbarHeight = 42;
constexpr int kProfilePicker = 101;
constexpr int kNewProfile = 102;
constexpr int kGameRoom = 103;

std::wstring ProfileName(int id) { return L"Profile " + std::to_wstring(id); }

std::wstring ProfileCaption(int id) {
  return ProfileName(id) + L" - " + kAppName;
}

}  // namespace

ProfileWindow::ProfileWindow(Launcher& launcher, int id)
    : launcher_(launcher), id_(id) {}

bool ProfileWindow::RegisterWindowClass(HINSTANCE instance) {
  WNDCLASSW window_class{};
  window_class.lpfnWndProc = WindowProc;
  window_class.hInstance = instance;
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
  window_class.lpszClassName = kWindowClass;
  return RegisterClassW(&window_class) != 0;
}

bool ProfileWindow::Open(HINSTANCE instance, const CefString& url) {
  const std::wstring caption = ProfileCaption(id_);
  const HWND window = CreateWindowExW(0, kWindowClass, caption.c_str(),
                                      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                      CW_USEDEFAULT, CW_USEDEFAULT, 1120, 800,
                                      nullptr, nullptr, instance, this);
  if (!window) {
    return false;
  }
  if (!CreateToolbar(instance) || !CreateBrowser(url)) {
    DestroyWindow(window);
    return false;
  }

  ShowWindow(window, SW_SHOWNORMAL);
  return true;
}

void ProfileWindow::Activate() {
  if (IsIconic(window_)) {
    ShowWindow(window_, SW_RESTORE);
  }
  SetForegroundWindow(window_);
}

void ProfileWindow::RefreshProfiles(const std::vector<int>& profiles) {
  SendMessageW(profile_picker_, CB_RESETCONTENT, 0, 0);
  for (const int id : profiles) {
    const std::wstring name = ProfileName(id);
    const LRESULT item = SendMessageW(profile_picker_, CB_ADDSTRING, 0,
                                      reinterpret_cast<LPARAM>(name.c_str()));
    if (item < 0) {
      continue;
    }
    SendMessageW(profile_picker_, CB_SETITEMDATA, item, id);
    if (id == id_) {
      SendMessageW(profile_picker_, CB_SETCURSEL, item, 0);
    }
  }
}

void ProfileWindow::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  launcher_.OnBrowserOpened();
  if (!browser->IsPopup()) {
    browser_ = browser;
    ResizeBrowser();
  }
}

void ProfileWindow::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
  if (browser_ && browser_->IsSame(browser)) {
    browser_ = nullptr;
  }
  launcher_.OnBrowserClosed();
}

void ProfileWindow::OnTitleChange(CefRefPtr<CefBrowser> browser,
                                  const CefString& title) {
  if (browser->IsPopup()) {
    SetWindowTextW(browser->GetHost()->GetWindowHandle(),
                   title.ToWString().c_str());
  } else if (window_) {
    std::wstring caption = ProfileCaption(id_);
    if (!title.empty()) {
      caption = title.ToWString() + L" - " + caption;
    }
    SetWindowTextW(window_, caption.c_str());
  }
}

void ProfileWindow::OnLoadError(CefRefPtr<CefBrowser> browser,
                                CefRefPtr<CefFrame> frame, ErrorCode error,
                                const CefString& error_text,
                                const CefString& /*failed_url*/) {
  if (frame->IsMain() && error != ERR_ABORTED) {
    OnTitleChange(browser,
                  L"Page unavailable (" + error_text.ToWString() + L")");
  }
}

LRESULT CALLBACK ProfileWindow::WindowProc(HWND window, UINT message,
                                           WPARAM w_param, LPARAM l_param) {
  if (message == WM_NCCREATE) {
    const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(l_param);
    auto* self = static_cast<ProfileWindow*>(creation->lpCreateParams);
    self->window_ = window;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }

  auto* self = reinterpret_cast<ProfileWindow*>(
      GetWindowLongPtrW(window, GWLP_USERDATA));
  if (!self) {
    return DefWindowProcW(window, message, w_param, l_param);
  }

  // WM_NCDESTROY removes the launcher's reference during this call.
  const CefRefPtr<ProfileWindow> keep_alive(self);
  return self->HandleMessage(message, w_param, l_param);
}

bool ProfileWindow::CreateToolbar(HINSTANCE instance) {
  const HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
  const auto add_control = [this, instance, font](const wchar_t* type,
                                                  const wchar_t* label,
                                                  DWORD style, int id, int left,
                                                  int width, int height) {
    const HWND control = CreateWindowExW(
        0, type, label, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, left, 8,
        width, height, window_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    if (control) {
      SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
    return control;
  };

  game_room_ = add_control(L"BUTTON", L"Game Room", BS_PUSHBUTTON, kGameRoom,
                           10, 108, 26);
  profile_picker_ = add_control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL,
                                kProfilePicker, 128, 160, 220);
  new_profile_ = add_control(L"BUTTON", L"New Profile", BS_PUSHBUTTON,
                             kNewProfile, 298, 108, 26);
  if (!game_room_ || !profile_picker_ || !new_profile_) {
    return false;
  }

  RefreshProfiles(launcher_.profiles().ids());
  return true;
}

bool ProfileWindow::CreateBrowser(const CefString& url) {
  CefRequestContextSettings profile_settings;
  CefString(&profile_settings.cache_path) =
      launcher_.profiles().GetProfilePath(id_).wstring();
  profile_settings.persist_session_cookies = true;
  CefRefPtr<CefRequestContext> request_context =
      CefRequestContext::CreateContext(profile_settings,
                                       new FlashRequestContextHandler);

  RECT bounds{};
  GetClientRect(window_, &bounds);
  bounds.top = kToolbarHeight;
  bounds.bottom = std::max(bounds.bottom, bounds.top);
  CefWindowInfo browser_window;
  browser_window.SetAsChild(window_, bounds);

  CefBrowserSettings browser_settings;
  browser_settings.plugins = STATE_ENABLED;
  return static_cast<bool>(CefBrowserHost::CreateBrowserSync(
      browser_window, this, url, browser_settings, nullptr, request_context));
}

LRESULT ProfileWindow::HandleMessage(UINT message, WPARAM w_param,
                                     LPARAM l_param) {
  switch (message) {
    case WM_SIZE:
      ResizeBrowser();
      return 0;
    case WM_COMMAND:
      HandleCommand(w_param, reinterpret_cast<HWND>(l_param));
      return 0;
    case WM_CLOSE:
      if (!browser_ || browser_->GetHost()->TryCloseBrowser()) {
        DestroyWindow(window_);
      }
      return 0;
    case WM_NCDESTROY: {
      const HWND window = window_;
      SetWindowLongPtrW(window, GWLP_USERDATA, 0);
      window_ = nullptr;
      launcher_.OnWindowClosed(id_);
      return DefWindowProcW(window, message, w_param, l_param);
    }
    default:
      return DefWindowProcW(window_, message, w_param, l_param);
  }
}

void ProfileWindow::HandleCommand(WPARAM w_param, HWND sender) {
  if (!sender) {
    return;
  }

  const WORD notification = HIWORD(w_param);
  switch (LOWORD(w_param)) {
    case kGameRoom:
      if (sender == game_room_ && notification == BN_CLICKED && browser_) {
        browser_->GetMainFrame()->LoadURL(kGameRoomUrl);
      }
      break;
    case kNewProfile:
      if (sender == new_profile_ && notification == BN_CLICKED) {
        launcher_.CreateAndOpenProfile(window_);
      }
      break;
    case kProfilePicker:
      if (sender == profile_picker_ && notification == CBN_SELENDOK) {
        OpenSelectedProfile();
      }
      break;
    default:
      break;
  }
}

void ProfileWindow::OpenSelectedProfile() {
  const LRESULT item = SendMessageW(profile_picker_, CB_GETCURSEL, 0, 0);
  if (item == CB_ERR) {
    return;
  }

  const LRESULT selected_id =
      SendMessageW(profile_picker_, CB_GETITEMDATA, item, 0);
  if (selected_id > 0 && selected_id != id_) {
    RefreshProfiles(launcher_.profiles().ids());
    launcher_.OpenProfile(static_cast<int>(selected_id));
  }
}

void ProfileWindow::ResizeBrowser() {
  if (!browser_) {
    return;
  }

  RECT bounds{};
  GetClientRect(window_, &bounds);
  SetWindowPos(browser_->GetHost()->GetWindowHandle(), nullptr, 0,
               kToolbarHeight, bounds.right,
               std::max(0L, bounds.bottom - kToolbarHeight),
               SWP_NOACTIVATE | SWP_NOZORDER);
}

}  // namespace play_apparatus
