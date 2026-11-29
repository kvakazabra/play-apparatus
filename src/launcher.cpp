#include "launcher.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>

#include "app_constants.h"
#include "browser_app.h"
#include "include/cef_app.h"
#include "include/cef_command_line.h"
#include "profile_window.h"

namespace play_apparatus {
namespace {

constexpr std::size_t kMaxPathLength = 32768;

void ShowError(const wchar_t* message, HWND owner = nullptr) {
  MessageBoxW(owner, message, kAppName, MB_OK | MB_ICONERROR);
}

std::filesystem::path GetExecutableDirectory() {
  std::array<wchar_t, kMaxPathLength> path{};
  const DWORD length =
      GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
  if (length == 0 || length >= path.size()) {
    return {};
  }
  return std::filesystem::path(path.data()).parent_path();
}

std::filesystem::path GetLocalAppDataDirectory() {
  std::array<wchar_t, kMaxPathLength> path{};
  const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", path.data(),
                                               static_cast<DWORD>(path.size()));
  if (length == 0 || length >= path.size()) {
    return {};
  }
  return path.data();
}

}  // namespace

int Launcher::Run(const CefMainArgs& arguments, void* sandbox_info) {
  const std::filesystem::path executable_directory = GetExecutableDirectory();
  if (executable_directory.empty()) {
    ShowError(L"Could not locate the launcher executable.");
    return 1;
  }

  const std::filesystem::path flash_dll =
      executable_directory / L"Flash" / L"pepflashplayer.dll";
  std::error_code error;
  if (!std::filesystem::is_regular_file(flash_dll, error)) {
    ShowError(L"Pepper Flash is missing from the launcher directory.");
    return 1;
  }

  const std::filesystem::path local_app_data = GetLocalAppDataDirectory();
  if (local_app_data.empty()) {
    ShowError(L"Could not locate Local AppData.");
    return 1;
  }
  const std::filesystem::path app_data = local_app_data / L"PlayApparatus";
  const std::filesystem::path profile_directory = app_data / L"Profiles";
  std::filesystem::create_directories(profile_directory, error);
  if (error) {
    ShowError(L"Could not create the launcher data directory.");
    return 1;
  }

  // Hold the exclusive lock until CEF finishes writing profile data.
  const HANDLE lock =
      CreateFileW((app_data / L"launcher.lock").c_str(), GENERIC_WRITE, 0,
                  nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (lock == INVALID_HANDLE_VALUE) {
    ShowError(
        GetLastError() == ERROR_SHARING_VIOLATION
            ? L"Play Apparatus is already running. Use its notification-area "
              L"icon to open a profile."
            : L"Could not lock the launcher data directory.");
    return 1;
  }
  const std::unique_ptr<void, decltype(&CloseHandle)> data_lock(lock,
                                                                &CloseHandle);

  CefRefPtr<CefCommandLine> command_line = CefCommandLine::CreateCommandLine();
  command_line->InitFromString(GetCommandLineW());
  CefString start_url = command_line->GetSwitchValue("url");
  if (start_url.empty()) {
    start_url = kGameRoomUrl;
  }
  Launcher launcher(arguments.instance, profile_directory,
                    std::move(start_url));
  if (!launcher.profiles_.Load()) {
    ShowError(L"Could not load browser profiles.");
    return 1;
  }

  CefSettings settings;
  settings.no_sandbox = sandbox_info == nullptr;
  CefString(&settings.root_cache_path) = profile_directory.wstring();
  CefString(&settings.user_data_path) = (app_data / L"BrowserData").wstring();
  CefString(&settings.log_file) = (app_data / L"cef.log").wstring();
  if (!CefInitialize(arguments, settings, new BrowserApp(launcher, flash_dll),
                     sandbox_info)) {
    ShowError(L"Could not initialize CEF 87.");
    return 1;
  }

  CefRunMessageLoop();
  CefShutdown();
  launcher.profiles_.PurgeDeletedProfiles();
  return launcher.exit_code_;
}

Launcher::Launcher(HINSTANCE instance, std::filesystem::path profile_directory,
                   CefString start_url)
    : instance_(instance),
      profiles_(std::move(profile_directory)),
      start_url_(std::move(start_url)),
      tray_(*this),
      settings_window_(*this) {}

Launcher::~Launcher() = default;

void Launcher::Start() {
  if (!ProfileWindow::RegisterWindowClass(instance_) ||
      !tray_.Create(instance_)) {
    ShowError(
        L"Could not initialize the launcher or its notification-area icon.");
    exit_code_ = 1;
    Quit();
  } else if (!OpenProfile(profiles_.ReadLastOpenedId())) {
    ShowSettings();
  }
}

void Launcher::Quit() {
  if (quitting_) {
    return;
  }
  quitting_ = true;
  tray_.Destroy();
  settings_window_.Destroy();

  // Closing a window can remove it from windows_ through a CEF callback.
  const auto windows = windows_;
  for (const auto& entry : windows) {
    entry.second->Close();
  }
  QuitWhenIdle();
}

void Launcher::ShowSettings() {
  if (!quitting_ && !settings_window_.Show(instance_)) {
    ShowError(L"Could not open Settings.");
  }
}

bool Launcher::OpenProfile(int id) {
  const Profile* profile = profiles_.Find(id);
  if (quitting_ || !profile) {
    return false;
  }
  const auto existing = windows_.find(id);
  if (existing != windows_.end()) {
    if (existing->second->is_closing()) {
      return false;
    }
    existing->second->Activate();
  } else {
    CefRefPtr<ProfileWindow> window = new ProfileWindow(*this, *profile);
    windows_.emplace(id, window);
    if (!window->Open(instance_, start_url_)) {
      windows_.erase(id);
      ShowError(L"Could not open the browser for this profile.");
      return false;
    }
  }
  OnProfileActivated(id);
  profiles_.RememberLastOpenedId(id);
  return true;
}

void Launcher::CloseProfile(int id) {
  const auto existing = windows_.find(id);
  if (!quitting_ && existing != windows_.end()) {
    const CefRefPtr<ProfileWindow> window = existing->second;
    window->Close();
  }
}

const Profile* Launcher::CurrentProfile() const {
  for (auto id = activation_order_.rbegin(); id != activation_order_.rend();
       ++id) {
    const auto window = windows_.find(*id);
    if (window != windows_.end() && !window->second->is_closing()) {
      if (const Profile* profile = profiles_.Find(*id)) {
        return profile;
      }
    }
  }
  return nullptr;
}

void Launcher::CreateProfile(HWND owner) {
  if (quitting_) {
    return;
  }
  const int id = profiles_.Create();
  if (id == 0) {
    ShowError(L"Could not create a profile directory.", owner);
  } else {
    settings_window_.RefreshProfiles(id);
  }
}

void Launcher::RenameProfile(int id, std::wstring_view name, HWND owner) {
  if (quitting_) {
    return;
  }
  if (profiles_.Rename(id, name)) {
    const auto window = windows_.find(id);
    if (window != windows_.end()) {
      window->second->SetProfileName(name);
    }
    settings_window_.RefreshProfiles(id);
  } else {
    ShowError(L"Could not rename the profile.", owner);
  }
}

void Launcher::DeleteProfile(int id, HWND owner) {
  if (quitting_) {
    return;
  }
  if (!profiles_.QueueDeletion(id)) {
    ShowError(L"Could not delete the profile.", owner);
    return;
  }
  CloseProfile(id);
  settings_window_.RefreshProfiles();
}

void Launcher::OnProfileActivated(int id) {
  if (quitting_ ||
      (!activation_order_.empty() && activation_order_.back() == id)) {
    return;
  }
  activation_order_.erase(
      std::remove(activation_order_.begin(), activation_order_.end(), id),
      activation_order_.end());
  activation_order_.push_back(id);
}

void Launcher::OnWindowClosed(int id) {
  windows_.erase(id);
  activation_order_.erase(
      std::remove(activation_order_.begin(), activation_order_.end(), id),
      activation_order_.end());
  QuitWhenIdle();
}

void Launcher::OnBrowserOpened() { ++browser_count_; }

void Launcher::OnBrowserClosed() {
  --browser_count_;
  QuitWhenIdle();
}

void Launcher::QuitWhenIdle() const {
  if (quitting_ && browser_count_ == 0 && windows_.empty()) {
    CefQuitMessageLoop();
  }
}

}  // namespace play_apparatus
