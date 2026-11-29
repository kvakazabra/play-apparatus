#include "profile_store.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace play_apparatus {
namespace {

constexpr std::string_view kProfilePrefix = "profile-";
constexpr wchar_t kLastProfileFile[] = L"last-profile.txt";

}  // namespace

ProfileStore::ProfileStore(std::filesystem::path directory)
    : directory_(std::move(directory)) {}

bool ProfileStore::Load() {
  ids_.clear();
  std::error_code error;
  for (std::filesystem::directory_iterator entry(directory_, error), end;
       !error && entry != end; entry.increment(error)) {
    if (!entry->is_directory(error)) {
      continue;
    }

    const std::string name = entry->path().filename().u8string();
    if (name.compare(0, kProfilePrefix.size(), kProfilePrefix) != 0) {
      continue;
    }

    int id = 0;
    const char* const name_end = name.data() + name.size();
    const std::from_chars_result parsed =
        std::from_chars(name.data() + kProfilePrefix.size(), name_end, id);
    if (parsed.ec == std::errc{} && parsed.ptr == name_end && id > 0 &&
        name == GetProfilePath(id).filename().u8string()) {
      ids_.push_back(id);
    }
  }
  if (error) {
    return false;
  }

  std::sort(ids_.begin(), ids_.end());
  return !ids_.empty() || Create() != 0;
}

int ProfileStore::Create() {
  if (!ids_.empty() && ids_.back() == std::numeric_limits<int>::max()) {
    return 0;
  }

  const int id = ids_.empty() ? 1 : ids_.back() + 1;
  std::error_code error;
  if (!std::filesystem::create_directory(GetProfilePath(id), error)) {
    return 0;
  }
  ids_.push_back(id);
  return id;
}

int ProfileStore::ReadLastOpenedId() const {
  int selected = 0;
  std::ifstream last_profile(directory_ / kLastProfileFile);
  if (last_profile >> selected &&
      std::binary_search(ids_.begin(), ids_.end(), selected)) {
    return selected;
  }
  return ids_.front();
}

void ProfileStore::RememberLastOpenedId(int id) const {
  std::ofstream last_profile(directory_ / kLastProfileFile);
  last_profile << id << '\n';
}

std::filesystem::path ProfileStore::GetProfilePath(int id) const {
  return directory_ / (std::string(kProfilePrefix) + std::to_string(id));
}

}  // namespace play_apparatus
