#pragma once
#include <algorithm>
#include <string>
#include <string_view>

#include "buffer/utf8.hpp"

namespace markdow::platform::detail {

// The caller has stripped the OS root. No folding, unescaping or resolution here.
inline bool normalized_parts(std::string_view path) {
  if (!is_valid_utf8(path) || path.find_first_of("\\:*?\"<>|") != path.npos) return false;
  for (unsigned char c : path)
    if (c < 32 || c == 127) return false;
  for (;;) {
    auto slash = path.find('/');
    auto part = path.substr(0, slash);
    if (part.empty() || part.ends_with(' ') || part.ends_with('.')) return false;
    if (slash == path.npos) return true;
    path.remove_prefix(slash + 1);
  }
}

inline std::string resource_path(std::string_view document, std::string_view relative) {
  if (relative.size() > 4096 || std::ranges::count(relative, '/') >= 64 ||
      !normalized_parts(document) || !normalized_parts(relative)) return {};
  auto slash = document.rfind('/');
  std::string path;
  if (slash != document.npos) path = document.substr(0, slash + 1);
  return path.append(relative);
}

}  // namespace markdow::platform::detail
