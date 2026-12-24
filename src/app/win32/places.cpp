#include "app/win32/places.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>
#include <vector>

#include "buffer/hash.hpp"

namespace markdow::app {

static std::wstring value_name(std::wstring path) {  // the same for every spelling of upper and lower case
  ::CharUpperBuffW(path.data(), static_cast<DWORD>(path.size()));
  const std::string_view bytes(reinterpret_cast<const char*>(path.data()), path.size() * sizeof(wchar_t));
  wchar_t name[17];
  swprintf(name, 17, L"%016llx", static_cast<unsigned long long>(fnv1a64(bytes)));
  return name;
}

std::optional<Place> stored_place(const wchar_t* key, const std::wstring& plain_path) {
  char bytes[sizeof(Place)];
  DWORD size = sizeof bytes;
  if (::RegGetValueW(HKEY_CURRENT_USER, key, value_name(plain_path).c_str(), RRF_RT_REG_BINARY, nullptr, bytes, &size) != ERROR_SUCCESS)
    return std::nullopt;
  return decode_place({bytes, size});
}

void store_place(const wchar_t* key, const std::wstring& plain_path, Place place) {
  FILETIME now;
  ::GetSystemTimeAsFileTime(&now);
  place.used = static_cast<uint64_t>(now.dwHighDateTime) << 32 | now.dwLowDateTime;
  const std::string bytes = encode_place(place);
  const std::wstring own = value_name(plain_path);
  if (::RegSetKeyValueW(HKEY_CURRENT_USER, key, own.c_str(), REG_BINARY, bytes.data(), static_cast<DWORD>(bytes.size())) != ERROR_SUCCESS)
    return;
  HKEY opened = nullptr;
  if (::RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ | KEY_SET_VALUE, &opened) != ERROR_SUCCESS) return;
  std::vector<std::pair<uint64_t, std::wstring>> others;  // when used; damaged ones first
  for (DWORD i = 0;; ++i) {
    wchar_t name[256];
    char data[sizeof(Place)];
    DWORD length = 256, size = sizeof data;
    const LSTATUS read = ::RegEnumValueW(opened, i, name, &length, nullptr, nullptr, reinterpret_cast<BYTE*>(data), &size);
    if (read != ERROR_SUCCESS && read != ERROR_MORE_DATA) break;
    if (read == ERROR_MORE_DATA && length >= 256) continue;  // not one of ours
    const auto old = read == ERROR_SUCCESS ? decode_place({data, size}) : std::nullopt;
    if (own != name) others.emplace_back(old ? old->used : 0, name);
  }
  if (others.size() >= kMaxPlaces) {
    std::ranges::sort(others);
    for (size_t i = 0; i + kMaxPlaces <= others.size(); ++i) ::RegDeleteValueW(opened, others[i].second.c_str());
  }
  ::RegCloseKey(opened);
}

bool forget_places(const wchar_t* key) {
  const LSTATUS done = ::RegDeleteTreeW(HKEY_CURRENT_USER, key);
  return done == ERROR_SUCCESS || done == ERROR_FILE_NOT_FOUND;
}

}  // namespace markdow::app
