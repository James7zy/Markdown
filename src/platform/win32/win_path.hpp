// Win32 path conversion (spec MKD-47 W6), exposed so Windows tests can check the exact result:
// Wine does not enforce MAX_PATH, so only the string itself proves the long-path handling.
#pragma once
#include <string>

#include "platform/platform.hpp"

namespace markdow::platform::win32 {

std::string from_utf16(const std::wstring& text);

// Absolute, without "." and "..", and never of another place: std::filesystem::absolute() of MinGW turns
// \\server\share into C:\server\share. Empty when the system cannot tell.
std::wstring full_path(const std::wstring& path);

// UTF-8 -> UTF-16 absolute path. Paths of kLongPathFrom characters or more get the \\?\ (or \\?\UNC\) prefix,
// so they work without the LongPathsEnabled policy; CreateDirectoryW's own limit is 248 (MAX_PATH - 12).
inline constexpr size_t kLongPathFrom = 248;
std::wstring to_win_path(const std::string& utf8);
// The path of `name` in the same directory as `target` (a to_win_path result), with the long-path prefix
// when the sibling reaches kLongPathFrom even though the target did not (spec MKD-44 S6).
std::wstring sibling_path(const std::wstring& target, const std::wstring& name);

// Where a file is now that is gone from `path`, renamed or moved on its volume (spec MKD-44): only with the same identity,
// size and time as `known`. Empty if it is nowhere, or the file system cannot look for it.
std::wstring moved_to(const std::string& path, const FileVersion& known);
// The name that GetFinalPathNameByHandleW gives, as a user would write it. Empty for the Recycle Bin and other $ folders.
std::wstring user_path(const std::wstring& final);

}  // namespace markdow::platform::win32
