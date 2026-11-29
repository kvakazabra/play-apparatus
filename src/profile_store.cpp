#include "profile_store.h"

#include <windows.h>

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "include/internal/cef_string.h"

namespace play_apparatus {
namespace {

constexpr std::string_view kProfilePrefix = "profile-";
constexpr std::string_view kDeletionPrefix = "delete-profile-";
constexpr wchar_t kLastProfileFile[] = L"last-profile.txt";
constexpr wchar_t kProfileNameFile[] = L"display-name.txt";

int ParseId(std::string_view name, std::string_view prefix) {
  if (name.substr(0, prefix.size()) != prefix) {
    return 0;
  }
  name.remove_prefix(prefix.size());
  if (name.empty() || name.front() < '1' || name.front() > '9') {
    return 0;
  }
  int id = 0;
  const char* end = name.data() + name.size();
  const auto parsed = std::from_chars(name.data(), end, id);
  return parsed.ec == std::errc{} && parsed.ptr == end ? id : 0;
}

std::wstring DefaultName(int id) { return L"Profile " + std::to_wstring(id); }

std::wstring ReadName(const std::filesystem::path& profile_path, int id) {
  std::ifstream file(profile_path / kProfileNameFile, std::ios::binary);
  std::string utf8;
  if (std::getline(file, utf8)) {
    std::wstring name = CefString(utf8).ToWString();
    if (!name.empty() && name.size() <= kMaxProfileNameLength &&
        name.find_first_of(L"\r\n") == std::wstring::npos &&
        name.find(L'\0') == std::wstring::npos) {
      return name;
    }
  }
  return DefaultName(id);
}

}  // namespace

ProfileStore::ProfileStore(std::filesystem::path directory)
    : directory_(std::move(directory)) {}

bool ProfileStore::Load() {
  profiles_.clear();
  pending_deletions_.clear();
  highest_id_ = 0;
  std::vector<int> ids;
  std::error_code error;
  for (std::filesystem::directory_iterator entry(directory_, error), end;
       !error && entry != end; entry.increment(error)) {
    const std::string name = entry->path().filename().u8string();
    if (const int id = ParseId(name, kProfilePrefix); id != 0) {
      if (entry->is_directory(error)) {
        ids.push_back(id);
        highest_id_ = std::max(highest_id_, id);
      }
    } else if (const int deleted = ParseId(name, kDeletionPrefix);
               deleted != 0) {
      if (entry->is_regular_file(error)) {
        pending_deletions_.insert(deleted);
        highest_id_ = std::max(highest_id_, deleted);
      }
    }
  }
  if (error) {
    return false;
  }

  std::sort(ids.begin(), ids.end());
  for (const int id : ids) {
    if (pending_deletions_.count(id) == 0) {
      profiles_.push_back({id, ReadName(GetProfilePath(id), id)});
    }
  }
  PurgeDeletedProfiles();
  return !profiles_.empty() || Create() != 0;
}

int ProfileStore::Create() {
  if (highest_id_ == std::numeric_limits<int>::max()) {
    return 0;
  }

  const int id = highest_id_ + 1;
  std::error_code error;
  if (!std::filesystem::create_directory(GetProfilePath(id), error)) {
    return 0;
  }
  highest_id_ = id;
  profiles_.push_back({id, DefaultName(id)});
  return id;
}

bool ProfileStore::Rename(int id, std::wstring_view name) {
  const auto profile =
      std::find_if(profiles_.begin(), profiles_.end(),
                   [id](const Profile& p) { return p.id == id; });
  if (profile == profiles_.end() || name.empty() ||
      name.size() > kMaxProfileNameLength ||
      name.find_first_of(L"\r\n") != std::wstring_view::npos ||
      name.find(L'\0') != std::wstring_view::npos) {
    return false;
  }

  const auto profile_path = GetProfilePath(id);
  const auto destination = profile_path / kProfileNameFile;
  const auto temporary = profile_path / L"display-name.tmp";
  std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
  file << CefString(std::wstring(name)).ToString() << '\n';
  file.close();
  if (!file ||
      !MoveFileExW(temporary.c_str(), destination.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    return false;
  }
  profile->name = name;
  return true;
}

bool ProfileStore::QueueDeletion(int id) {
  const auto profile =
      std::find_if(profiles_.begin(), profiles_.end(),
                   [id](const Profile& p) { return p.id == id; });
  if (profile == profiles_.end()) {
    return false;
  }
  // The marker stays outside the browser directory so a partial removal can
  // be retried safely after the next launch.
  std::ofstream marker(DeletionMarker(id));
  marker.close();
  if (!marker) {
    return false;
  }
  pending_deletions_.insert(id);
  profiles_.erase(profile);
  return true;
}

void ProfileStore::PurgeDeletedProfiles() {
  if (pending_deletions_.empty()) {
    return;
  }
  std::error_code error;
  const auto root = std::filesystem::canonical(directory_, error);
  if (error) {
    return;
  }
  for (auto it = pending_deletions_.begin(); it != pending_deletions_.end();) {
    const auto target = root / GetProfilePath(*it).filename();
    const DWORD attributes = GetFileAttributesW(target.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES &&
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
      std::filesystem::remove(target, error);
    } else {
      std::filesystem::remove_all(target, error);
    }
    if (!error) {
      std::filesystem::remove(DeletionMarker(*it), error);
    }
    it = error ? std::next(it) : pending_deletions_.erase(it);
  }
}

int ProfileStore::ReadLastOpenedId() const {
  int selected = 0;
  std::ifstream last_profile(directory_ / kLastProfileFile);
  if (last_profile >> selected && Find(selected)) {
    return selected;
  }
  return profiles_.empty() ? 0 : profiles_.front().id;
}

void ProfileStore::RememberLastOpenedId(int id) const {
  std::ofstream last_profile(directory_ / kLastProfileFile);
  last_profile << id << '\n';
}

std::filesystem::path ProfileStore::GetProfilePath(int id) const {
  return directory_ / (std::string(kProfilePrefix) + std::to_string(id));
}

const Profile* ProfileStore::Find(int id) const {
  const auto profile =
      std::find_if(profiles_.begin(), profiles_.end(),
                   [id](const Profile& p) { return p.id == id; });
  return profile == profiles_.end() ? nullptr : &*profile;
}

std::filesystem::path ProfileStore::DeletionMarker(int id) const {
  return directory_ / (std::string(kDeletionPrefix) + std::to_string(id));
}

}  // namespace play_apparatus
