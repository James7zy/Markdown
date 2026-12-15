#pragma once

#include "platform/platform.hpp"

namespace markdow::platform::win32 {

inline bool confirm_publication(FileVersion& owned, const FileVersion& written, const FileVersion& observed) {
  owned = observed;
  return written.matches(owned);
}

}  // namespace markdow::platform::win32
