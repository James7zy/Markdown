// Spec MKD-47 W6 (gate-2 Major): the long-path prefix is checked on the string, not inferred from Wine.
#include "platform/win32/win_path.hpp"
#include "test.hpp"

using markdow::platform::win32::kLongPathFrom;
using markdow::platform::win32::to_win_path;

namespace {
std::string path_of_length(size_t n) {  // "C:\" + 'a' * (n - 3)
  return "C:\\" + std::string(n - 3, 'a');
}
}  // namespace

TEST(win_path_short_stays_plain) {
  CHECK(to_win_path(path_of_length(kLongPathFrom - 1)) == std::wstring(L"C:\\") + std::wstring(kLongPathFrom - 4, L'a'));
}

TEST(win_path_long_gets_prefix) {
  for (size_t n : {kLongPathFrom, size_t{259}, size_t{260}, size_t{600}}) {
    const std::wstring w = to_win_path(path_of_length(n));
    CHECK(w.rfind(L"\\\\?\\C:\\", 0) == 0);
    CHECK_EQ(w.size(), n + 4);
  }
}

TEST(win_path_long_unc_gets_unc_prefix) {
  const std::wstring w = to_win_path("\\\\server\\share\\" + std::string(300, 'b'));
  CHECK(w.rfind(L"\\\\?\\UNC\\server\\share\\", 0) == 0);
}

TEST(win_path_normalises_slashes_and_dots) {
  CHECK(to_win_path("C:/x/./y/../z.md") == L"C:\\x\\z.md");
}

TEST(win_path_rejects_invalid_utf8) { CHECK(to_win_path("C:\\\xff").empty()); }
