#ifndef PLAY_APPARATUS_SRC_LAUNCHER_H_
#define PLAY_APPARATUS_SRC_LAUNCHER_H_

#include <windows.h>

#include <filesystem>
#include <map>

#include "include/cef_app.h"
#include "include/cef_base.h"
#include "profile_store.h"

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
  bool OpenProfile(int id);
  void CreateAndOpenProfile(HWND owner);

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
  std::map<int, CefRefPtr<ProfileWindow>> windows_;
  int browser_count_ = 0;
  int exit_code_ = 0;
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_LAUNCHER_H_
