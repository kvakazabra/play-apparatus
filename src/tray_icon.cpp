#include "tray_icon.h"

#include <shellapi.h>
#include <windows.h>

#include <string>
#include <string_view>

#include "app_constants.h"
#include "app_resource.h"
#include "launcher.h"
#include "profile_store.h"

namespace play_apparatus {
namespace {

constexpr wchar_t kWindowClass[] = L"PlayApparatus.TrayIcon";
constexpr UINT kIconId = 1;
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kSettingsCommand = 1;
constexpr UINT kCloseAllCommand = 2;
constexpr UINT kCloseProfileCommand = 3;
constexpr UINT kFirstProfileCommand = 4;

NOTIFYICONDATAW IconData(HWND window) {
  NOTIFYICONDATAW icon{};
  icon.cbSize = sizeof(icon);
  icon.hWnd = window;
  icon.uID = kIconId;
  return icon;
}

std::wstring EscapeMenuLabel(std::wstring_view name) {
  std::wstring label;
  for (const wchar_t character : name) {
    if (character == L'&') {
      label += L'&';
    }
    label += character;
  }
  return label;
}

}  // namespace

TrayIcon::TrayIcon(Launcher& launcher) : launcher_(launcher) {}

TrayIcon::~TrayIcon() { Destroy(); }

bool TrayIcon::Create(HINSTANCE instance) {
  taskbar_created_message_ = RegisterWindowMessageW(L"TaskbarCreated");

  WNDCLASSW window_class{};
  window_class.lpfnWndProc = WindowProc;
  window_class.hInstance = instance;
  window_class.lpszClassName = kWindowClass;
  if (!RegisterClassW(&window_class)) {
    return false;
  }

  icon_ = static_cast<HICON>(LoadImageW(
      instance, MAKEINTRESOURCEW(IDI_PLAY_APPARATUS), IMAGE_ICON,
      GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
  if (!icon_) {
    return false;
  }

  // A hidden top-level window receives the Explorer restart broadcast.
  window_ = CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClass, kAppName, WS_POPUP,
                            0, 0, 0, 0, nullptr, nullptr, instance, this);
  if (!window_ || !AddIcon()) {
    Destroy();
    return false;
  }
  return true;
}

void TrayIcon::Destroy() {
  if (window_) {
    NOTIFYICONDATAW icon = IconData(window_);
    Shell_NotifyIconW(NIM_DELETE, &icon);
    DestroyWindow(window_);
    window_ = nullptr;
  }
  if (icon_) {
    DestroyIcon(icon_);
    icon_ = nullptr;
  }
}

bool TrayIcon::AddIcon() {
  NOTIFYICONDATAW icon = IconData(window_);
  icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
  icon.uCallbackMessage = kTrayMessage;
  icon.hIcon = icon_;
  lstrcpynW(icon.szTip, kAppName, ARRAYSIZE(icon.szTip));
  if (!Shell_NotifyIconW(NIM_ADD, &icon)) {
    return false;
  }
  icon.uVersion = NOTIFYICON_VERSION_4;
  return Shell_NotifyIconW(NIM_SETVERSION, &icon) != FALSE;
}

LRESULT CALLBACK TrayIcon::WindowProc(HWND window, UINT message, WPARAM w_param,
                                      LPARAM l_param) {
  if (message == WM_NCCREATE) {
    const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(l_param);
    auto* self = static_cast<TrayIcon*>(creation->lpCreateParams);
    self->window_ = window;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  auto* self =
      reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  return self ? self->HandleMessage(message, w_param, l_param)
              : DefWindowProcW(window, message, w_param, l_param);
}

LRESULT TrayIcon::HandleMessage(UINT message, WPARAM w_param, LPARAM l_param) {
  if (taskbar_created_message_ != 0 && message == taskbar_created_message_) {
    AddIcon();
    return 0;
  }
  switch (message) {
    case kTrayMessage:
      if (HIWORD(l_param) == kIconId) {
        switch (LOWORD(l_param)) {
          case WM_LBUTTONDBLCLK:
          case NIN_KEYSELECT:
            launcher_.ShowSettings();
            break;
          case WM_CONTEXTMENU:
            ShowMenu({static_cast<short>(LOWORD(w_param)),
                      static_cast<short>(HIWORD(w_param))});
            break;
        }
      }
      return 0;
    case WM_COMMAND:
      if (l_param == 0 && HIWORD(w_param) == 0) {
        HandleMenuCommand(LOWORD(w_param));
      }
      return 0;
    case WM_CLOSE:
      return 0;
    default:
      return DefWindowProcW(window_, message, w_param, l_param);
  }
}

void TrayIcon::ShowMenu(POINT position) {
  const HMENU menu = CreatePopupMenu();
  const HMENU profiles = CreatePopupMenu();
  if (!menu || !profiles ||
      !AppendMenuW(menu, MF_STRING, kSettingsCommand, L"Settings") ||
      !AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(profiles),
                   L"Profiles")) {
    if (profiles) {
      DestroyMenu(profiles);
    }
    if (menu) {
      DestroyMenu(menu);
    }
    return;
  }

  menu_profile_ids_.clear();
  for (const Profile& profile : launcher_.profiles().entries()) {
    const auto command =
        kFirstProfileCommand + static_cast<UINT>(menu_profile_ids_.size());
    if (command > MAXWORD ||
        !AppendMenuW(profiles, MF_STRING, command,
                     EscapeMenuLabel(profile.name).c_str())) {
      break;
    }
    menu_profile_ids_.push_back(profile.id);
  }
  if (menu_profile_ids_.empty()) {
    AppendMenuW(profiles, MF_STRING | MF_GRAYED, 0, L"No profiles");
  }
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  const Profile* current = launcher_.CurrentProfile();
  // Keep the command tied to the profile named when the menu was opened.
  menu_close_profile_id_ = current ? current->id : 0;
  if (current) {
    const std::wstring label = L"Close " + EscapeMenuLabel(current->name);
    AppendMenuW(menu, MF_STRING, kCloseProfileCommand, label.c_str());
  } else {
    AppendMenuW(menu, MF_STRING | MF_GRAYED, kCloseProfileCommand,
                L"Close Profile");
  }
  AppendMenuW(menu, MF_STRING, kCloseAllCommand, L"Close All");

  if ((position.x == -1 && position.y == -1) ||
      (position.x == 0 && position.y == 0)) {
    GetCursorPos(&position);
  }
  const HWND owner = window_;
  SetForegroundWindow(owner);
  TrackPopupMenu(menu, TPM_RIGHTBUTTON, position.x, position.y, 0, owner,
                 nullptr);
  PostMessageW(owner, WM_NULL, 0, 0);
  DestroyMenu(menu);
}

void TrayIcon::HandleMenuCommand(UINT command) {
  if (command == kSettingsCommand) {
    launcher_.ShowSettings();
  } else if (command == kCloseAllCommand) {
    launcher_.Quit();
  } else if (command == kCloseProfileCommand) {
    launcher_.CloseProfile(menu_close_profile_id_);
  } else if (command >= kFirstProfileCommand &&
             command - kFirstProfileCommand < menu_profile_ids_.size()) {
    launcher_.OpenProfile(menu_profile_ids_[command - kFirstProfileCommand]);
  }
}

}  // namespace play_apparatus
