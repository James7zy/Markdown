#include <cstring>

#include "test.hpp"
#include "test_temp.hpp"

// Usage: markdow-unit [name-prefix]
int main(int argc, char** argv) {
  // Keep relative trace names ASCII, even under a non-ASCII Windows temp directory.
  const auto original = std::filesystem::current_path();
  std::filesystem::current_path(mt::fixtures.root());
  const char* filter = argc > 1 ? argv[1] : "";
  int ran = 0, failed_cases = 0;
  for (const auto& c : mt::registry()) {
    if (std::strncmp(c.name, filter, std::strlen(filter)) != 0) continue;
    const int before = mt::failures();
    c.fn();
    ++ran;
    const bool ok = mt::failures() == before;
    if (!ok) ++failed_cases;
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", c.name);
  }
  std::filesystem::current_path(original);
  if (!mt::fixtures.cleanup()) return 1;
  std::printf("%d tests, %d failed\n", ran, failed_cases);
  return failed_cases == 0 && ran > 0 ? 0 : 1;
}
