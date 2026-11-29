#ifndef PLAY_APPARATUS_SRC_SETTINGS_WINDOW_H_
#define PLAY_APPARATUS_SRC_SETTINGS_WINDOW_H_

#include <windows.h>

namespace play_apparatus {

class Launcher;

class SettingsWindow {
 public:
  explicit SettingsWindow(Launcher& launcher);
  ~SettingsWindow();
  SettingsWindow(const SettingsWindow&) = delete;
  SettingsWindow& operator=(const SettingsWindow&) = delete;

  bool Show(HINSTANCE instance);
  void Destroy();
  void RefreshProfiles(int selected_id = 0);

 private:
  static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w_param,
                                     LPARAM l_param);

  bool Create(HINSTANCE instance);
  LRESULT HandleMessage(UINT message, WPARAM w_param, LPARAM l_param);
  void HandleCommand(WORD id, WORD notification);
  int SelectedProfileId() const;
  void UpdateSelection();
  void RenameSelection();
  void DeleteSelection();

  Launcher& launcher_;
  HWND window_ = nullptr;
  HWND profile_list_ = nullptr;
  HWND name_edit_ = nullptr;
  HWND rename_button_ = nullptr;
  HWND delete_button_ = nullptr;
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_SETTINGS_WINDOW_H_
