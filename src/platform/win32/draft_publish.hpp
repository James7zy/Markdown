#pragma once

#include "platform/platform.hpp"

namespace markdow::platform::win32 {

inline bool confirm_publication(FileVersion& owned, const FileVersion& written, const FileVersion& observed) {
  // The destination may have been replaced immediately after our successful rename.
  owned = written;
  return owned.matches(observed);
}

}  // namespace markdow::platform::win32
