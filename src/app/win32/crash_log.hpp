#pragma once
#include <string>

namespace markdow::app {
// Call once, after COM initialization, before creating the main window.
void install_crash_log(const std::string& local) noexcept;
}  // namespace markdow::app
