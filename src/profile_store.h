#ifndef PLAY_APPARATUS_SRC_PROFILE_STORE_H_
#define PLAY_APPARATUS_SRC_PROFILE_STORE_H_

#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace play_apparatus {

inline constexpr int kMaxProfileNameLength = 80;

struct Profile {
  int id;
  std::wstring name;
};

// Discovers browser profiles on disk and records which one to reopen.
class ProfileStore {
 public:
  explicit ProfileStore(std::filesystem::path directory);

  bool Load();

  // Returns the new profile ID, or zero if the directory could not be created.
  int Create();
  bool Rename(int id, std::wstring_view name);
  bool QueueDeletion(int id);

  // Call before CEF starts or after it releases the browser storage.
  void PurgeDeletedProfiles();

  // Call after Load() succeeds.
  int ReadLastOpenedId() const;
  void RememberLastOpenedId(int id) const;
  std::filesystem::path GetProfilePath(int id) const;
  const Profile* Find(int id) const;

  const std::vector<Profile>& entries() const { return profiles_; }

 private:
  std::filesystem::path DeletionMarker(int id) const;

  std::filesystem::path directory_;
  std::vector<Profile> profiles_;
  std::set<int> pending_deletions_;
  int highest_id_ = 0;
};

}  // namespace play_apparatus

#endif  // PLAY_APPARATUS_SRC_PROFILE_STORE_H_
