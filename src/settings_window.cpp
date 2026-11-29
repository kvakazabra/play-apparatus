#include "settings_window.h"

#include <windows.h>

#include <array>
#include <string>
#include <string_view>

#include "app_constants.h"
#include "app_resource.h"
#include "launcher.h"
#include "profile_store.h"

namespace play_apparatus {
namespace {

constexpr wchar_t kWindowClass[] = L"PlayApparatus.SettingsWindow";
constexpr int kProfileList = 201;
constexpr int kNameEdit = 202;
constexpr int kNewProfile = 203;
constexpr int kRenameProfile = 204;
constexpr int kDeleteProfile = 205;

}  // namespace

SettingsWindow::SettingsWindow(Launcher& launcher) : launcher_(launcher) {}

SettingsWindow::~SettingsWindow() { Destroy(); }

bool SettingsWindow::Show(HINSTANCE instance) {
  if (!window_ && !Create(instance)) {
    return false;
  }
  ShowWindow(window_, IsIconic(window_) ? SW_RESTORE : SW_SHOW);
  SetForegroundWindow(window_);
  return true;
}

void SettingsWindow::Destroy() {
  if (window_) {
    DestroyWindow(window_);
  }
}

bool SettingsWindow::Create(HINSTANCE instance) {
  WNDCLASSW window_class{};
  window_class.lpfnWndProc = WindowProc;
  window_class.hInstance = instance;
  window_class.hIcon =
      LoadIconW(instance, MAKEINTRESOURCEW(IDI_PLAY_APPARATUS));
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
  window_class.lpszClassName = kWindowClass;
  if (!RegisterClassW(&window_class) &&
      GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    return false;
  }

  constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
  RECT bounds{0, 0, 448, 282};
  AdjustWindowRect(&bounds, kStyle, FALSE);
  if (!CreateWindowExW(0, kWindowClass, L"Play Apparatus Settings", kStyle,
                       CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left,
                       bounds.bottom - bounds.top, nullptr, nullptr, instance,
                       this)) {
    return false;
  }

  const HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
  const auto add_control = [this, instance, font](
                               const wchar_t* type, const wchar_t* text,
                               DWORD style, DWORD extended_style, int id,
                               RECT layout) {
    const HWND control = CreateWindowExW(
        extended_style, type, text, WS_CHILD | WS_VISIBLE | style, layout.left,
        layout.top, layout.right - layout.left, layout.bottom - layout.top,
        window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance,
        nullptr);
    if (control) {
      SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
    return control;
  };

  profile_list_ =
      add_control(L"LISTBOX", L"",
                  WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                  WS_EX_CLIENTEDGE, kProfileList, {16, 16, 432, 160});
  const HWND label =
      add_control(L"STATIC", L"Profile name", 0, 0, 0, {16, 172, 432, 190});
  name_edit_ = add_control(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
                           WS_EX_CLIENTEDGE, kNameEdit, {16, 192, 432, 216});
  const HWND new_button = add_control(L"BUTTON", L"New Profile", WS_TABSTOP, 0,
                                      kNewProfile, {16, 234, 120, 264});
  rename_button_ = add_control(L"BUTTON", L"Rename", WS_TABSTOP, 0,
                               kRenameProfile, {220, 234, 320, 264});
  delete_button_ = add_control(L"BUTTON", L"Delete", WS_TABSTOP, 0,
                               kDeleteProfile, {332, 234, 432, 264});
  if (!profile_list_ || !label || !name_edit_ || !new_button ||
      !rename_button_ || !delete_button_) {
    Destroy();
    return false;
  }

  SendMessageW(name_edit_, EM_SETLIMITTEXT, kMaxProfileNameLength, 0);
  RefreshProfiles();
  return true;
}

void SettingsWindow::RefreshProfiles(int selected_id) {
  if (!window_) {
    return;
  }
  if (selected_id == 0) {
    selected_id = SelectedProfileId();
  }

  SendMessageW(profile_list_, LB_RESETCONTENT, 0, 0);
  LRESULT selected_item = 0;
  for (const Profile& profile : launcher_.profiles().entries()) {
    const LRESULT item =
        SendMessageW(profile_list_, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(profile.name.c_str()));
    if (item < 0) {
      continue;
    }
    SendMessageW(profile_list_, LB_SETITEMDATA, item, profile.id);
    if (profile.id == selected_id) {
      selected_item = item;
    }
  }
  SendMessageW(profile_list_, LB_SETCURSEL, selected_item, 0);
  UpdateSelection();
}

LRESULT CALLBACK SettingsWindow::WindowProc(HWND window, UINT message,
                                            WPARAM w_param, LPARAM l_param) {
  if (message == WM_NCCREATE) {
    const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(l_param);
    auto* self = static_cast<SettingsWindow*>(creation->lpCreateParams);
    self->window_ = window;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  auto* self = reinterpret_cast<SettingsWindow*>(
      GetWindowLongPtrW(window, GWLP_USERDATA));
  return self ? self->HandleMessage(message, w_param, l_param)
              : DefWindowProcW(window, message, w_param, l_param);
}

LRESULT SettingsWindow::HandleMessage(UINT message, WPARAM w_param,
                                      LPARAM l_param) {
  switch (message) {
    case WM_COMMAND:
      HandleCommand(LOWORD(w_param), HIWORD(w_param));
      return 0;
    case WM_CLOSE:
      ShowWindow(window_, SW_HIDE);
      return 0;
    case WM_NCDESTROY: {
      const HWND window = window_;
      SetWindowLongPtrW(window, GWLP_USERDATA, 0);
      window_ = nullptr;
      return DefWindowProcW(window, message, w_param, l_param);
    }
    default:
      return DefWindowProcW(window_, message, w_param, l_param);
  }
}

void SettingsWindow::HandleCommand(WORD id, WORD notification) {
  if (id == kProfileList && notification == LBN_SELCHANGE) {
    UpdateSelection();
  } else if (notification == BN_CLICKED) {
    switch (id) {
      case kNewProfile:
        launcher_.CreateProfile(window_);
        break;
      case kRenameProfile:
        RenameSelection();
        break;
      case kDeleteProfile:
        DeleteSelection();
        break;
    }
  }
}

int SettingsWindow::SelectedProfileId() const {
  const LRESULT item = SendMessageW(profile_list_, LB_GETCURSEL, 0, 0);
  if (item == LB_ERR) {
    return 0;
  }
  const LRESULT id = SendMessageW(profile_list_, LB_GETITEMDATA, item, 0);
  return id == LB_ERR ? 0 : static_cast<int>(id);
}

void SettingsWindow::UpdateSelection() {
  const Profile* profile = launcher_.profiles().Find(SelectedProfileId());
  SetWindowTextW(name_edit_, profile ? profile->name.c_str() : L"");
  EnableWindow(name_edit_, profile != nullptr);
  EnableWindow(rename_button_, profile != nullptr);
  EnableWindow(delete_button_, profile != nullptr);
}

void SettingsWindow::RenameSelection() {
  const int id = SelectedProfileId();
  if (id == 0) {
    return;
  }

  std::array<wchar_t, kMaxProfileNameLength + 1> text{};
  GetWindowTextW(name_edit_, text.data(), static_cast<int>(text.size()));
  const std::wstring_view name(text.data());
  const std::size_t start = name.find_first_not_of(L" \t");
  if (start == std::wstring_view::npos) {
    MessageBoxW(window_, L"Enter a profile name.", kAppName,
                MB_OK | MB_ICONINFORMATION);
    return;
  }
  const std::size_t end = name.find_last_not_of(L" \t");
  launcher_.RenameProfile(id, name.substr(start, end - start + 1), window_);
}

void SettingsWindow::DeleteSelection() {
  const int id = SelectedProfileId();
  const Profile* profile = launcher_.profiles().Find(id);
  if (!profile) {
    return;
  }
  const std::wstring message =
      L"Delete \"" + profile->name +
      L"\"? Its windows will close, and its saved sign-in and site data will "
      L"be erased when Play Apparatus exits.";
  if (MessageBoxW(window_, message.c_str(), L"Delete Profile",
                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) {
    launcher_.DeleteProfile(id, window_);
  }
}

}  // namespace play_apparatus
