#ifndef PLAY_APPARATUS_SRC_PROFILE_STORE_H_
#define PLAY_APPARATUS_SRC_PROFILE_STORE_H_

#include <filesystem>
#include <vector>

namespace play_apparatus {

// Discovers browser profiles on disk and records which one to reopen.
class ProfileStore {
 public:
  explicit ProfileStore(std::filesystem::path directory);

  bool Load();

  // Returns the new profile ID, or zero if the directory could not be created.
  int Create();

  // Call after Load() succeeds.
  int ReadLastOpenedId() const;
  void RememberLastOpenedId(int id) const;
  std::filesystem::path GetProfilePath(int id) const;

  const std::vector<int>& ids() const { return ids_; }

 private:
  std::filesystem::path directory_;
  std::vector<int> ids_;
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_PROFILE_STORE_H_
