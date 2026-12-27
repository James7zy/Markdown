// Spec MKD-47 W6 (gate-2 Major): the long-path prefix is checked on the string, not inferred from Wine.
#include <windows.h>

#include "platform/win32/win_path.hpp"
#include "test.hpp"
#include "test_temp.hpp"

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
  for (size_t n : {size_t{248}, size_t{259}, size_t{260}, size_t{600}}) {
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

TEST(win_full_path_stays_in_its_place) {
  using markdow::platform::win32::full_path;
  for (const wchar_t* same : {L"\\\\server\\share\\文.md", L"\\\\?\\C:\\a\\x.md", L"\\\\?\\UNC\\server\\share\\x.md", L"C:\\a\\x.md",
                              L"\\\\?\\C:\\dot.\\x.md."})  // there, these are names of their own
    CHECK(full_path(same) == same);
  CHECK(to_win_path("\\\\?\\C:\\dot.\\x.md.") == L"\\\\?\\C:\\dot.\\x.md.");
  CHECK(full_path(L"//server/share/x.md") == L"\\\\server\\share\\x.md");
  CHECK(full_path(L"C:/a/b/../x.md") == L"C:\\a\\x.md");
  const auto here = full_path(L".");
  CHECK(here.size() > 2 && here[1] == L':');
  CHECK(full_path(L"x.md") == here + (here.back() == L'\\' ? L"" : L"\\") + L"x.md");
  CHECK(full_path(L"").empty());
}

TEST(win_path_rejects_invalid_utf8) { CHECK(to_win_path("C:\\\xff").empty()); }

// Spec MKD-44 S6 (gate-2 m2): temp and set-aside names next to the target are long-path safe too.
using markdow::platform::win32::sibling_path;

TEST(win_sibling_path_gets_prefix_when_it_grows_past_the_limit) {
  const std::wstring target = to_win_path("C:\\" + std::string(230, 'd') + "\\a.md");  // 238: stays plain
  CHECK(target.rfind(L"\\\\?\\", 0) != 0);
  const std::wstring s = sibling_path(target, L".a.md.1.markdow-tmp");  // 253
  CHECK(s.rfind(L"\\\\?\\C:\\", 0) == 0);
  CHECK(s.ends_with(L"\\.a.md.1.markdow-tmp"));
  CHECK(sibling_path(L"C:\\d\\a.md", L"b") == L"C:\\d\\b");
  const std::wstring longer = to_win_path(path_of_length(300));
  CHECK(sibling_path(longer, L"b").rfind(L"\\\\?\\C:\\", 0) == 0);
  const std::wstring unc = L"\\\\server\\share\\" + std::wstring(225, L'x') + L"\\a.md";  // 245 characters
  CHECK(sibling_path(unc, L".a.md.1.markdow-tmp").rfind(L"\\\\?\\UNC\\server\\share\\", 0) == 0);
}

TEST(win_user_path_is_not_in_the_recycle_bin) {
  using markdow::platform::win32::user_path;
  CHECK(user_path(L"\\\\?\\C:\\文 档\\a.md") == L"C:\\文 档\\a.md");
  CHECK(user_path(L"\\\\?\\C:\\a\\$b.md") == L"C:\\a\\$b.md");
  CHECK(user_path(L"\\\\?\\C:\\a\\end.") == L"\\\\?\\C:\\a\\end.");  // without the prefix it is another name
  CHECK(user_path(L"\\\\?\\C:\\$Recycle.Bin\\S-1-5\\$RSL78B8.md").empty());
  CHECK(user_path(L"\\\\?\\c:\\$Extend\\$Deleted\\0012").empty());
  CHECK(user_path(L"\\\\?\\Volume{1}\\a.md").empty());
  CHECK(user_path(L"").empty());
}

TEST(win_moved_to_finds_only_the_same_file) {
  using namespace markdow;
  using platform::win32::moved_to;
  namespace fs = std::filesystem;
  const auto root = mt::fixtures.root() / L"moved 文";
  fs::create_directories(root / L"from" / L"deep");
  fs::create_directories(root / L"to");
  const auto name = [](const fs::path& p) { return platform::win32::from_utf16(p.wstring()); };
  const auto a = root / L"from" / L"deep" / L"a.md";
  CHECK(platform::write_file(name(a), "text"));
  const auto known = platform::file_version(name(a));
  CHECK(moved_to(name(a), known).empty());  // it is there
  const auto b = root / L"to" / L"改名🙂.md";
  fs::rename(a, b);
  fs::copy_file(b, root / L"to" / L"copy.md");
  CHECK_EQ(name(moved_to(name(a), {})), "");
  // Wine looks only below the nearest folder that is left, Windows on the whole volume.
  if (!::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) CHECK_EQ(name(moved_to(name(a), known)), name(b));
  fs::remove(root / L"from" / L"deep");
  const auto here = root / L"from" / L"b.md";
  fs::rename(b, here);
  CHECK_EQ(name(moved_to(name(a), known)), name(here));
  fs::rename(root / L"from", root / L"to" / L"later");
  CHECK_EQ(name(moved_to(name(here), known)), name(root / L"to" / L"later" / L"b.md"));
  CHECK(platform::write_file(name(root / L"to" / L"later" / L"b.md"), "longer text"));
  CHECK(moved_to(name(here), known).empty());
  fs::remove_all(root);
  CHECK(moved_to(name(here), known).empty());
}
