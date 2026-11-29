#include "profile_window.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <string_view>

#include "app_constants.h"
#include "app_resource.h"
#include "flash_request_context_handler.h"
#include "include/base/cef_bind.h"
#include "include/cef_browser.h"
#include "include/cef_frame.h"
#include "include/cef_request.h"
#include "include/cef_request_context.h"
#include "include/wrapper/cef_closure_task.h"
#include "launcher.h"
#include "profile_store.h"

namespace play_apparatus {
namespace {

constexpr wchar_t kWindowClass[] = L"PlayApparatus.ProfileWindow";
constexpr std::wstring_view kGamePage =
    L"https://gameroom.games.mail.ru/app1744756";
constexpr std::wstring_view kGamePageWithSlash =
    L"https://gameroom.games.mail.ru/app1744756/";
constexpr wchar_t kGamePlayPage[] =
    L"https://gameroom.games.mail.ru/app1744756/play";

void LoadGamePlayPage(CefRefPtr<CefFrame> frame) {
  if (frame->IsValid()) {
    frame->LoadURL(kGamePlayPage);
  }
}

}  // namespace

ProfileWindow::ProfileWindow(Launcher& launcher, const Profile& profile)
    : launcher_(launcher), id_(profile.id), profile_name_(profile.name) {}

bool ProfileWindow::RegisterWindowClass(HINSTANCE instance) {
  WNDCLASSW window_class{};
  window_class.lpfnWndProc = WindowProc;
  window_class.hInstance = instance;
  window_class.hIcon =
      LoadIconW(instance, MAKEINTRESOURCEW(IDI_PLAY_APPARATUS));
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
  window_class.lpszClassName = kWindowClass;
  return RegisterClassW(&window_class) != 0;
}

bool ProfileWindow::Open(HINSTANCE instance, const CefString& url) {
  const std::wstring caption = profile_name_ + L" - " + kAppName;
  const HWND window = CreateWindowExW(0, kWindowClass, caption.c_str(),
                                      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                      CW_USEDEFAULT, CW_USEDEFAULT, 1120, 800,
                                      nullptr, nullptr, instance, this);
  if (!window) {
    return false;
  }
  if (!CreateBrowser(url)) {
    DestroyWindow(window);
    return false;
  }

  ShowWindow(window, SW_SHOWNORMAL);
  return true;
}

void ProfileWindow::Activate() {
  ShowWindow(window_, IsIconic(window_) ? SW_RESTORE : SW_SHOW);
  SetForegroundWindow(window_);
}

void ProfileWindow::Close() {
  if (closing_) {
    return;
  }
  closing_ = true;
  ClosePopups();
  if (browser_) {
    browser_->GetHost()->CloseBrowser(true);
  } else if (window_) {
    DestroyWindow(window_);
  }
}

void ProfileWindow::ClosePopups() {
  const auto popups = popups_;
  for (const auto& popup : popups) {
    popup->GetHost()->CloseBrowser(true);
  }
}

void ProfileWindow::SetProfileName(std::wstring_view name) {
  profile_name_ = name;
  UpdateCaption();
}

bool ProfileWindow::OnBeforeBrowse(CefRefPtr<CefBrowser> /*browser*/,
                                   CefRefPtr<CefFrame> frame,
                                   CefRefPtr<CefRequest> request,
                                   bool /*user_gesture*/,
                                   bool /*is_redirect*/) {
  if (closing_ || !frame->IsMain() || request->GetMethod() != "GET") {
    return false;
  }
  const std::wstring url = request->GetURL().ToWString();
  if (url != kGamePage && url != kGamePageWithSlash) {
    return false;
  }

  // Start the replacement after CEF has canceled the original navigation.
  return CefPostTask(TID_UI, base::Bind(&LoadGamePlayPage, frame));
}

void ProfileWindow::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
  launcher_.OnBrowserOpened();
  if (browser->IsPopup()) {
    popups_.push_back(browser);
    if (closing_) {
      browser->GetHost()->CloseBrowser(true);
    } else {
      const HICON icon = LoadIconW(GetModuleHandleW(nullptr),
                                   MAKEINTRESOURCEW(IDI_PLAY_APPARATUS));
      SendMessageW(browser->GetHost()->GetWindowHandle(), WM_SETICON, ICON_BIG,
                   reinterpret_cast<LPARAM>(icon));
    }
  } else {
    browser_ = browser;
    ResizeBrowser();
  }
}

void ProfileWindow::OnGotFocus(CefRefPtr<CefBrowser> browser) {
  if (!closing_ && browser->IsPopup()) {
    const HWND popup =
        GetAncestor(browser->GetHost()->GetWindowHandle(), GA_ROOT);
    if (popup && popup == GetForegroundWindow()) {
      launcher_.OnProfileActivated(id_);
    }
  }
}

bool ProfileWindow::DoClose(CefRefPtr<CefBrowser> browser) {
  if (!closing_ && browser_ && browser_->IsSame(browser)) {
    closing_ = true;
    ClosePopups();
  }
  return false;
}

void ProfileWindow::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
  if (browser_ && browser_->IsSame(browser)) {
    browser_ = nullptr;
  } else {
    const auto popup = std::find_if(popups_.begin(), popups_.end(),
                                    [&browser](const auto& candidate) {
                                      return candidate->IsSame(browser);
                                    });
    if (popup != popups_.end()) {
      popups_.erase(popup);
    }
  }
  launcher_.OnBrowserClosed();
}

void ProfileWindow::OnTitleChange(CefRefPtr<CefBrowser> browser,
                                  const CefString& title) {
  if (browser->IsPopup()) {
    SetWindowTextW(browser->GetHost()->GetWindowHandle(),
                   title.ToWString().c_str());
  } else {
    page_title_ = title.ToWString();
    UpdateCaption();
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
    case WM_ACTIVATE:
      if (!closing_ && LOWORD(w_param) != WA_INACTIVE) {
        launcher_.OnProfileActivated(id_);
      }
      return DefWindowProcW(window_, message, w_param, l_param);
    case WM_SIZE:
      ResizeBrowser();
      return 0;
    case WM_CLOSE:
      if (!closing_) {
        ShowWindow(window_, SW_HIDE);
      } else if (!browser_ || browser_->GetHost()->TryCloseBrowser()) {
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

void ProfileWindow::ResizeBrowser() {
  if (!browser_) {
    return;
  }

  RECT bounds{};
  GetClientRect(window_, &bounds);
  SetWindowPos(browser_->GetHost()->GetWindowHandle(), nullptr, 0, 0,
               bounds.right, bounds.bottom, SWP_NOACTIVATE | SWP_NOZORDER);
}

void ProfileWindow::UpdateCaption() {
  if (!window_) {
    return;
  }
  std::wstring caption = profile_name_ + L" - " + kAppName;
  if (!page_title_.empty()) {
    caption = page_title_ + L" - " + caption;
  }
  SetWindowTextW(window_, caption.c_str());
}

}  // namespace play_apparatus
