#ifndef PLAY_APPARATUS_SRC_LAUNCHER_H_
#define PLAY_APPARATUS_SRC_LAUNCHER_H_

#include <windows.h>

#include <filesystem>
#include <map>
#include <string_view>
#include <vector>

#include "include/cef_app.h"
#include "include/cef_base.h"
#include "profile_store.h"
#include "settings_window.h"
#include "tray_icon.h"

namespace play_apparatus {

class ProfileWindow;

// Keeps one launcher window per open profile and tracks CEF browser lifetimes.
class Launcher {
 public:
  static int Run(const CefMainArgs& arguments, void* sandbox_info);

  ~Launcher();
  Launcher(const Launcher&) = delete;
  Launcher& operator=(const Launcher&) = delete;

  void Start();
  void Quit();
  void ShowSettings();
  bool OpenProfile(int id);
  void CloseProfile(int id);
  const Profile* CurrentProfile() const;
  void CreateProfile(HWND owner);
  void RenameProfile(int id, std::wstring_view name, HWND owner);
  void DeleteProfile(int id, HWND owner);

  void OnProfileActivated(int id);
  void OnWindowClosed(int id);
  void OnBrowserOpened();
  void OnBrowserClosed();

  const ProfileStore& profiles() const { return profiles_; }

 private:
  Launcher(HINSTANCE instance, std::filesystem::path profile_directory,
           CefString start_url);

  void QuitWhenIdle() const;

  HINSTANCE instance_;
  ProfileStore profiles_;
  CefString start_url_;
  TrayIcon tray_;
  SettingsWindow settings_window_;
  std::map<int, CefRefPtr<ProfileWindow>> windows_;
  std::vector<int> activation_order_;
  bool quitting_ = false;
  int browser_count_ = 0;
  int exit_code_ = 0;
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_LAUNCHER_H_
