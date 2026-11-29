#ifndef PLAY_APPARATUS_SRC_TRAY_ICON_H_
#define PLAY_APPARATUS_SRC_TRAY_ICON_H_

#include <windows.h>

#include <vector>

namespace play_apparatus {

class Launcher;

// Owns the shell notification icon and the window that receives its messages.
class TrayIcon {
 public:
  explicit TrayIcon(Launcher& launcher);
  ~TrayIcon();
  TrayIcon(const TrayIcon&) = delete;
  TrayIcon& operator=(const TrayIcon&) = delete;

  bool Create(HINSTANCE instance);
  void Destroy();

 private:
  static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w_param,
                                     LPARAM l_param);

  LRESULT HandleMessage(UINT message, WPARAM w_param, LPARAM l_param);
  bool AddIcon();
  void ShowMenu(POINT position);
  void HandleMenuCommand(UINT command);

  Launcher& launcher_;
  HWND window_ = nullptr;
  HICON icon_ = nullptr;
  UINT taskbar_created_message_ = 0;
  int menu_close_profile_id_ = 0;
  std::vector<int> menu_profile_ids_;
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_TRAY_ICON_H_
