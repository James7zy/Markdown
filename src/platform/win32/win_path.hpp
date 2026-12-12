// Win32 path conversion (spec MKD-47 W6), exposed so Windows tests can check the exact result:
// Wine does not enforce MAX_PATH, so only the string itself proves the long-path handling.
#pragma once
#include <string>

namespace markdow::platform::win32 {

// UTF-8 -> UTF-16 absolute path. Paths of kLongPathFrom characters or more get the \\?\ (or \\?\UNC\) prefix,
// so they work without the LongPathsEnabled policy; CreateDirectoryW's own limit is 248 (MAX_PATH - 12).
inline constexpr size_t kLongPathFrom = 248;
std::wstring to_win_path(const std::string& utf8);

}  // namespace markdow::platform::win32
