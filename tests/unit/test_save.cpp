// Spec MKD-44 part 1 (S1–S6): atomic save through the platform layer, on every backend.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "buffer/piece_tree.hpp"
#include "editor/document_source.hpp"
#include "platform/platform.hpp"
#ifdef _WIN32
#include <windows.h>
#include <sddl.h>
#include "platform/win32/win_path.hpp"
#else
#include <unistd.h>
#endif
#include "test.hpp"
#include "test_temp.hpp"

using namespace markdow;
namespace fs = std::filesystem;

namespace {

std::string utf8(const fs::path& p) {
  const std::u8string u = p.u8string();
  return std::string(u.begin(), u.end());
}

fs::path fresh_dir(const std::string& name) {
  const fs::path d = mt::fixtures.root() / ("markdow-save-" + name);
  fs::remove_all(d);
  fs::create_directories(d);
  return d;
}

std::string slurp(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void put(const fs::path& p, const std::string& bytes) {
  std::ofstream(p, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// Serves bytes from a string; optionally fails at the given offset.
auto from(const std::string& s, uint64_t fail_at = UINT64_MAX) {
  return [&s, fail_at](uint64_t off, std::span<char> out) {
    if (off + out.size() > fail_at) return false;
    std::copy_n(s.data() + off, out.size(), out.data());
    return true;
  };
}

size_t entries(const fs::path& d) {
  size_t n = 0;
  for ([[maybe_unused]] const auto& e : fs::directory_iterator(d)) ++n;
  return n;
}

}  // namespace

TEST(save_creates_a_new_file) {  // S1, S3
  const fs::path d = fresh_dir("new");
  const std::string text = "# 新文件\r\nbody\n";
  const auto r = platform::save_file(utf8(d / "a.md"), text.size(), from(text));
  CHECK(r.error == platform::SaveError::None);
  CHECK(slurp(d / "a.md") == text);
  CHECK_EQ(entries(d), 1u);  // no temp file left
}

TEST(save_replaces_and_handles_multiple_chunks) {  // S1, S3
  const fs::path d = fresh_dir("replace");
  put(d / "a.md", "old");
  std::string text(3u << 20, 'x');  // three 1 MiB chunks
  text[0] = 'A';
  text.back() = 'Z';
  CHECK(platform::save_file(utf8(d / "a.md"), text.size(), from(text)).error == platform::SaveError::None);
  CHECK(slurp(d / "a.md") == text);
  CHECK_EQ(entries(d), 1u);
}

TEST(save_empty_document) {
  const fs::path d = fresh_dir("empty");
  put(d / "a.md", "old");
  const std::string text;
  CHECK(platform::save_file(utf8(d / "a.md"), 0, from(text)).error == platform::SaveError::None);
  CHECK(slurp(d / "a.md").empty());
}

TEST(save_read_failure_keeps_the_original) {  // S2
  const fs::path d = fresh_dir("readfail");
  put(d / "a.md", "original");
  const std::string text(2u << 20, 'n');
  const auto r = platform::save_file(utf8(d / "a.md"), text.size(), from(text, 1u << 20));
  CHECK(r.error == platform::SaveError::Read);
  CHECK(slurp(d / "a.md") == "original");
  CHECK_EQ(entries(d), 1u);
}

TEST(save_into_missing_directory_fails_cleanly) {  // S2, S3
  const fs::path d = fresh_dir("nodir");
  const std::string text = "x";
  const auto r = platform::save_file(utf8(d / "missing" / "a.md"), 1, from(text));
  CHECK(r.error == platform::SaveError::CreateTemp);
  CHECK(!r.detail.empty());
  CHECK_EQ(entries(d), 0u);
}

TEST(save_over_a_file_we_are_reading) {  // S4: the Piece Tree keeps reading the old bytes
  const fs::path d = fresh_dir("open");
  const std::string old_text = "old contents\n";
  put(d / "a.md", old_text);
  auto src = platform::open_file_source(utf8(d / "a.md"));
  CHECK(src != nullptr);
  if (!src) return;
  const std::string text = "new contents, longer than before\n";
  const auto r = platform::save_file(utf8(d / "a.md"), text.size(), from(text));
  CHECK(r.error == platform::SaveError::None);
  CHECK(slurp(d / "a.md") == text);
  std::string got(old_text.size(), '\0');
  CHECK(src->read_at(0, std::span<char>(got.data(), got.size())));
  CHECK(got == old_text);
  // Saving again while the old source is still alive also works.
  CHECK(platform::save_file(utf8(d / "a.md"), old_text.size(), from(old_text)).error == platform::SaveError::None);
  CHECK(slurp(d / "a.md") == old_text);
  src.reset();  // once the old source closes, no temp or set-aside file is left behind
  CHECK_EQ(entries(d), 1u);
}

TEST(save_cjk_path) {  // S6
  const fs::path d = fresh_dir("cjk") / u8"笔记目录";
  fs::create_directories(d);
  const std::string text = "中文\n";
  CHECK(platform::save_file(utf8(d / u8"文档.md"), text.size(), from(text)).error == platform::SaveError::None);
  CHECK(slurp(d / u8"文档.md") == text);
}

#ifndef _WIN32
TEST(save_keeps_posix_permission_bits) {  // S5
  const fs::path d = fresh_dir("perm");
  put(d / "a.sh", "old");
  fs::permissions(d / "a.sh", fs::perms::owner_read | fs::perms::owner_write | fs::perms::owner_exec |
                                  fs::perms::group_read);
  const std::string text = "#!/bin/sh\n";
  CHECK(platform::save_file(utf8(d / "a.sh"), text.size(), from(text)).error == platform::SaveError::None);
  const auto p = fs::status(d / "a.sh").permissions();
  CHECK((p & fs::perms::all) ==
        (fs::perms::owner_read | fs::perms::owner_write | fs::perms::owner_exec | fs::perms::group_read));
}
#endif

// Gate-2 findings (MKD-44 part 1).
TEST(save_to_a_directory_fails_and_keeps_it) {  // B1
  const fs::path d = fresh_dir("isdir");
  fs::create_directories(d / "a.md");
  put(d / "a.md" / "child", "c");
  const std::string text = "x";
  const auto r = platform::save_file(utf8(d / "a.md"), 1, from(text));
  CHECK(r.error != platform::SaveError::None);
  CHECK(fs::is_directory(d / "a.md"));
  CHECK(slurp(d / "a.md" / "child") == "c");
  CHECK_EQ(entries(d), 1u);
}

TEST(save_ignores_a_stale_temp_file) {  // m1: a crashed run may leave one behind under a reused pid
  const fs::path d = fresh_dir("stale");
  put(d / "a.md", "old");
#ifdef _WIN32
  const unsigned long pid = ::GetCurrentProcessId();
#else
  const unsigned long pid = static_cast<unsigned long>(::getpid());
#endif
  put(d / (".a.md." + std::to_string(pid) + ".markdow-tmp"), "stale");
  const std::string text = "new";
  CHECK(platform::save_file(utf8(d / "a.md"), text.size(), from(text)).error == platform::SaveError::None);
  CHECK(slurp(d / "a.md") == "new");
}

TEST(save_again_while_two_sources_hold_old_versions) {  // M2
  const fs::path d = fresh_dir("twosrc");
  put(d / "a.md", "v1");
  auto s1 = platform::open_file_source(utf8(d / "a.md"));
  const std::string v2 = "v2", v3 = "v3";
  CHECK(platform::save_file(utf8(d / "a.md"), v2.size(), from(v2)).error == platform::SaveError::None);
  auto s2 = platform::open_file_source(utf8(d / "a.md"));
  CHECK(platform::save_file(utf8(d / "a.md"), v3.size(), from(v3)).error == platform::SaveError::None);
  CHECK(slurp(d / "a.md") == "v3");
  s1.reset();
  s2.reset();
  CHECK_EQ(entries(d), 1u);
}

#ifdef _WIN32
TEST(save_over_a_read_only_file_fails_cleanly) {  // M1: Windows refuses to replace read-only files
  const fs::path d = fresh_dir("readonly");
  put(d / "a.md", "old");
  fs::permissions(d / "a.md", fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                  fs::perm_options::remove);
  const std::string text = "new";
  const auto r = platform::save_file(utf8(d / "a.md"), text.size(), from(text));
  CHECK(r.error == platform::SaveError::Replace);
  CHECK(slurp(d / "a.md") == "old");
  CHECK_EQ(entries(d), 1u);
  fs::permissions(d / "a.md", fs::perms::owner_write, fs::perm_options::add);
}

// MKD-44: what the old file has besides its text. Wine maps permissions to mode bits and has no streams: only real Windows can tell.
bool in_wine() { return ::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr; }
std::string sddl(const fs::path& p, SECURITY_INFORMATION what = DACL_SECURITY_INFORMATION) {
  DWORD n = 0;
  ::GetFileSecurityW(p.c_str(), what, nullptr, 0, &n);
  std::vector<char> sd(n);
  char* text = nullptr;
  if (!n || !::GetFileSecurityW(p.c_str(), what, sd.data(), n, &n) ||
      !::ConvertSecurityDescriptorToStringSecurityDescriptorA(sd.data(), SDDL_REVISION_1, what, &text, nullptr)) return "none";
  const std::string s = text;
  ::LocalFree(text);
  return s;
}
bool allow(const fs::path& p, const std::string& text) {
  PSECURITY_DESCRIPTOR sd = nullptr;
  if (!::ConvertStringSecurityDescriptorToSecurityDescriptorA(text.c_str(), SDDL_REVISION_1, &sd, nullptr)) return false;
  const bool ok = ::SetFileSecurityW(p.c_str(), DACL_SECURITY_INFORMATION, sd);
  ::LocalFree(sd);
  return ok;
}
std::string data_of(const fs::path& p) {  // asks for nothing but the data
  const HANDLE h = ::CreateFileW(p.c_str(), FILE_READ_DATA, 7, nullptr, OPEN_EXISTING, 0, nullptr);
  char text[16];
  DWORD n = 0;
  if (h == INVALID_HANDLE_VALUE || !::ReadFile(h, text, sizeof text, &n, nullptr)) n = 0;
  ::CloseHandle(h);
  return std::string(text, n);
}
std::string owner(const fs::path& p) { return sddl(p, OWNER_SECURITY_INFORMATION).substr(2); }
platform::SaveResult save_text(const fs::path& p, const std::string& text) {
  return platform::save_file(utf8(p), text.size(), from(text), platform::file_version(utf8(p)));
}

TEST(save_keeps_windows_permissions) {
  if (in_wine()) return;
  const fs::path d = fresh_dir("acl"), a = d / L"私有.md";
  put(a, "old");
  const std::string me = owner(a), inherited = sddl(a);
  for (const std::string& access : {"D:PAI(A;;FA;;;" + me + ")", "D:P(A;;FA;;;" + me + ")(A;;FR;;;BG)", "D:(A;;FR;;;BG)" + inherited.substr(inherited.find('('))}) {
    CHECK(allow(a, access));
    const std::string before = sddl(a);
    CHECK(before != inherited);
    CHECK(save_text(a, "new").error == platform::SaveError::None);
    CHECK_EQ(sddl(a), before);
    CHECK(slurp(a) == "new");
  }
  // Not even while it is being written is the copy more open than the file.
  CHECK(allow(a, "D:P(A;;FA;;;" + me + ")"));
  std::string during;
  const std::string text = "text";
  CHECK(platform::save_file(utf8(a), text.size(), [&](uint64_t, std::span<char> out) {
    for (const auto& e : fs::directory_iterator(d))
      if (e.path() != a) during = sddl(e.path());
    std::copy_n(text.data(), out.size(), out.data());
    return true;
  }).error == platform::SaveError::None);
  CHECK_EQ(during, sddl(a));
  // Permissions that change meanwhile hold.
  const std::string late = "D:P(A;;FA;;;" + me + ")(A;;FR;;;SY)";
  CHECK(platform::save_file(utf8(a), text.size(), [&](uint64_t, std::span<char> out) {
    CHECK(allow(a, late));
    std::copy_n(text.data(), out.size(), out.data());
    return true;
  }).error == platform::SaveError::None);
  CHECK_EQ(sddl(a), late);
  // One that is moved here keeps what it had: nothing is worked out anew from this folder.
  fs::create_directory(d / "private");
  CHECK(allow(d / "private", "D:P(A;OICI;FA;;;" + me + ")"));
  put(d / "private" / "m.md", "old");
  fs::rename(d / "private" / "m.md", d / "m.md");
  const std::string moved = sddl(d / "m.md");
  CHECK(moved != inherited);
  CHECK(save_text(d / "m.md", "new").error == platform::SaveError::None);
  CHECK_EQ(sddl(d / "m.md"), moved);
  for (const std::string& access : {std::string("D:NO_ACCESS_CONTROL"), "D:P(D;;FW;;;BG)(A;;FA;;;" + me + ")"}) {
    CHECK(allow(a, access));
    CHECK(save_text(a, "new").error == platform::SaveError::None);
    CHECK_EQ(sddl(a), access);
  }
  CHECK_EQ(entries(d), 3u);
}

TEST(save_asks_before_it_loses_permissions) {
  if (in_wine()) return;
  const fs::path d = fresh_dir("unknown"), a = d / "a.md";
  put(a, "old");
  const std::string inherited = sddl(a), me = owner(a);
  CHECK(allow(a, "D:P(A;;0x1101bf;;;OW)(A;;0x1101bf;;;" + me + ")"));  // not even its owner may read or change them
  CHECK_EQ(sddl(a), "none");
  const auto r = save_text(a, "new");
  CHECK(r.error == platform::SaveError::Unkept);
  CHECK(r.detail.starts_with("访问权限：") && r.detail.size() > 20);
  CHECK(data_of(a) == "old");
  CHECK_EQ(entries(d), 1u);
  CHECK(platform::save_file(utf8(a), 3, from("new"), platform::file_version(utf8(a)), platform::kLostAccess).error == platform::SaveError::None);
  CHECK(slurp(a) == "new");
  CHECK_EQ(sddl(a), inherited);
  CHECK_EQ(entries(d), 1u);
  // Two losses are named together, and agreeing to one is not agreeing to the other.
  put(a.wstring() + L":note", "kept");
  CHECK(allow(a, "D:P(A;;0x1101be;;;OW)(A;;0x1101be;;;" + me + ")"));  // nor read the data
  constexpr uint8_t both = platform::kLostAccess | platform::kLostStreams;
  for (const uint8_t accepted : {uint8_t{0}, uint8_t{platform::kLostAccess}, uint8_t{platform::kLostStreams}, both}) {
    const auto two = platform::save_file(utf8(a), 5, from("newer"), platform::file_version(utf8(a)), accepted);
    CHECK(two.error == (accepted == both ? platform::SaveError::None : platform::SaveError::Unkept));
    if (accepted != both) CHECK_EQ(two.lost, both);
    if (accepted != both) CHECK(two.detail.find("\n附加数据：") != std::string::npos);
    CHECK_EQ(entries(d), 1u);
  }
  CHECK(slurp(a) == "newer");
  CHECK(::GetFileAttributesW((a.wstring() + L":note").c_str()) == INVALID_FILE_ATTRIBUTES);
}

TEST(save_refuses_a_file_that_may_not_be_written) {
  if (in_wine()) return;
  const fs::path d = fresh_dir("denied"), a = d / "a.md";
  put(a, "old");
  const std::string me = owner(a), access = "D:P(A;;0x1600a9;;;" + me + ")";  // read, and change permissions
  CHECK(allow(a, access));
  const std::string before = sddl(a);
  const auto r = save_text(a, "new");
  CHECK(r.error == platform::SaveError::Replace);
  CHECK(r.detail.find("权限") != std::string::npos);
  CHECK(slurp(a) == "old");
  CHECK_EQ(sddl(a), before);
  CHECK_EQ(entries(d), 1u);
  // It may be written, but neither it nor anything in the folder may be deleted: no copy stays behind.
  CHECK(allow(a, "D:P(A;;0x1601bf;;;" + me + ")"));
  CHECK(allow(d, "D:P(A;OICI;0x1601bf;;;" + me + ")"));
  CHECK(save_text(a, "new").error == platform::SaveError::Replace);
  CHECK(slurp(a) == "old");
  CHECK(allow(d, "D:P(A;OICI;FA;;;" + me + ")"));
  CHECK_EQ(entries(d), 1u);
  CHECK(allow(a, "D:P(A;;FA;;;" + me + ")"));
}

TEST(save_keeps_windows_attributes_and_streams) {
  if (in_wine()) return;
  const fs::path d = fresh_dir("streams"), a = d / "a.md";
  put(a, "old");
  const std::string big(3u << 20, 'x');
  put(a.wstring() + L":note", "kept");
  put(a.wstring() + L":大", big);
  put(a.wstring() + L":empty", "");
  const HANDLE h = ::CreateFileW(a.c_str(), FILE_WRITE_ATTRIBUTES, 7, nullptr, OPEN_EXISTING, 0, nullptr);
  const FILETIME made{0x12345678, 0x01c00000};
  CHECK(::SetFileTime(h, &made, nullptr, nullptr));
  ::CloseHandle(h);
  const DWORD attrs = FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED;
  CHECK(::SetFileAttributesW(a.c_str(), attrs));
  for (const std::string text : {"new", "newer"}) {
    CHECK(save_text(a, text).error == platform::SaveError::None);
    CHECK(slurp(a) == text);
  }
  WIN32_FILE_ATTRIBUTE_DATA now{};
  CHECK(::GetFileAttributesExW(a.c_str(), GetFileExInfoStandard, &now));
  CHECK_EQ(now.dwFileAttributes, attrs);
  CHECK(::CompareFileTime(&now.ftCreationTime, &made) == 0);
  CHECK(slurp(a.wstring() + L":note") == "kept");
  CHECK(slurp(a.wstring() + L":大") == big);
  CHECK(::GetFileAttributesW((a.wstring() + L":empty").c_str()) != INVALID_FILE_ATTRIBUTES);
  CHECK_EQ(entries(d), 1u);
  // Data rights are enough, and a long path is no obstacle.
  const fs::path deep = fs::path(L"\\\\?\\" + fs::absolute(d).make_preferred().wstring()) / std::wstring(120, L'长') / std::wstring(120, L'夹');
  fs::create_directories(deep);
  const fs::path b = deep / "b.md";
  put(b, "old");
  put(b.wstring() + L":note", "kept");
  CHECK(allow(b, "D:P(A;;0x1700a7;;;" + owner(b) + ")"));  // read and write data and attributes, delete, permissions
  CHECK(save_text(b, "new").error == platform::SaveError::None);
  CHECK(data_of(b.wstring() + L":note") == "kept");
  for (const fs::path& p : {b, deep, deep.parent_path()}) CHECK(fs::remove(p));  // also: no other file is left in there. The library lists
                                                                                  // the wrong folder for a path this long and never ends removing it.
}
#else
TEST(save_through_a_symlink_keeps_the_link) {  // S7 (gate-2 m4)
  const fs::path d = fresh_dir("symlink");
  put(d / "real.md", "old");
  fs::create_symlink("real.md", d / "link.md");
  const std::string text = "new";
  CHECK(platform::save_file(utf8(d / "link.md"), text.size(), from(text)).error == platform::SaveError::None);
  CHECK(fs::is_symlink(d / "link.md"));
  CHECK(slurp(d / "real.md") == "new");
  CHECK_EQ(entries(d), 2u);
}
#endif

TEST(save_version_identity_rename_and_equal_metadata_replacement) {
  const auto d = fresh_dir("version-id");
  const auto p = d / u8"笔记.md";
  put(p, "");
  // MinGW's last_write_time setter may truncate to seconds. Give both files the same exact time.
  const auto time = std::chrono::floor<std::chrono::seconds>(fs::last_write_time(p));
  fs::last_write_time(p, time);
  const auto original = platform::file_version(utf8(p));
  CHECK_EQ(original.state, platform::FileState::Present);
  CHECK_EQ(original.size, 0u);
  CHECK_EQ(original, platform::file_version(utf8(p)));
  fs::create_hard_link(p, d / "alias");
  CHECK(original.same_file(platform::file_version(utf8(d / "alias"))));
  fs::rename(p, d / "moved");
  CHECK(original.same_file(platform::file_version(utf8(d / "moved"))));
  CHECK_EQ(platform::file_version(utf8(p)).state, platform::FileState::Missing);
  put(p, "");
  fs::last_write_time(p, time);
  const auto other = platform::file_version(utf8(p));
  CHECK_EQ(other.size, original.size);
  CHECK_EQ(other.modified, original.modified);
  CHECK(!other.same_file(original));
  const std::string text = "local";
  CHECK_EQ(platform::save_file(utf8(p), text.size(), from(text), original).error, platform::SaveError::Conflict);
  CHECK(slurp(p).empty());
  CHECK_EQ(entries(d), 3u);
}

TEST(save_version_rejects_same_length_edits_and_truncation_before_read) {
  const auto d = fresh_dir("version-edits");
  const auto p = d / "a.md";
  put(p, "old");
  const auto t = fs::last_write_time(p);
  const auto before = platform::file_version(utf8(p));
  put(p, "new");
  fs::last_write_time(p, t - std::chrono::seconds(10));
  const auto changed = platform::file_version(utf8(p));
  CHECK(before.same_file(changed));
  CHECK(before.modified != changed.modified);
  bool read = false;
  const auto result = platform::save_file(utf8(p), 1, [&](uint64_t, std::span<char>) {
    read = true;
    return false;
  }, before);
  CHECK_EQ(result.error, platform::SaveError::Conflict);
  CHECK(!read);
  CHECK_EQ(slurp(p), "new");
  const auto changed_time = fs::last_write_time(p);
  put(p, "n");
  fs::last_write_time(p, changed_time);
  const std::string text = "local";
  CHECK_EQ(platform::save_file(utf8(p), text.size(), from(text), changed).error, platform::SaveError::Conflict);
  CHECK_EQ(slurp(p), "n");
  CHECK_EQ(entries(d), 1u);
}

TEST(save_version_conditional_create_replace_and_deleted_target) {
  const auto d = fresh_dir("version-create");
  const auto p = d / "a.md";
  const auto path = utf8(p);
  const auto missing = platform::file_version(path);
  CHECK_EQ(missing.state, platform::FileState::Missing);
  const std::string first = "v1", second = "v2";
  CHECK_EQ(platform::save_file(path, 2, from(first), missing).error, platform::SaveError::None);
  CHECK_EQ(platform::save_file(path, 2, from(second), missing).error, platform::SaveError::Conflict);
  CHECK_EQ(slurp(p), first);
  const auto original = platform::file_version(path);
  auto held = platform::open_file_source(path);
  CHECK(held != nullptr);
  CHECK_EQ(platform::save_file(path, 2, from(second), original).error, platform::SaveError::None);
  CHECK_EQ(platform::save_file(path, 2, from(first), original).error, platform::SaveError::Conflict);
  CHECK_EQ(slurp(p), second);
  held.reset();
  const auto current = platform::file_version(path);
  fs::remove(p);
  CHECK_EQ(platform::save_file(path, 2, from(first), current).error, platform::SaveError::Conflict);
  CHECK_EQ(entries(d), 0u);
}

TEST(save_version_mutation_during_write_keeps_external_bytes) {
  for (bool exists : {true, false}) {
    const auto d = fresh_dir(exists ? "version-race" : "version-race-create");
    const auto p = d / "a.md";
    if (exists) put(p, "base");
    const auto before = platform::file_version(utf8(p));
    const auto r = platform::save_file(utf8(p), (1u << 20) + 1, [&](uint64_t at, std::span<char> out) {
      std::fill(out.begin(), out.end(), 'z');
      if (at > 0) put(p, "external");
      return true;
    }, before);
    CHECK_EQ(r.error, platform::SaveError::Conflict);
    CHECK(!r.detail.empty());
    CHECK_EQ(slurp(p), "external");
    CHECK_EQ(entries(d), 1u);
  }
}

TEST(save_version_target_that_goes_away_during_write_is_a_conflict) {
  const fs::path d = fresh_dir("version-gone");
  put(d / "a.md", "old");
  const std::string text = "new";
  const auto r = platform::save_file(utf8(d / "a.md"), text.size(), [&](uint64_t, std::span<char> out) {
    fs::rename(d / "a.md", d / "b.md");
    std::copy_n(text.data(), out.size(), out.data());
    return true;
  }, platform::file_version(utf8(d / "a.md")));
  CHECK(r.error == platform::SaveError::Conflict);
  CHECK(slurp(d / "b.md") == "old");
  CHECK_EQ(entries(d), 1u);
}

TEST(save_version_unavailable_is_never_permission_to_replace) {
  const auto d = fresh_dir("version-unavailable");
  auto bad = platform::file_version(utf8(d));
  CHECK_EQ(bad.state, platform::FileState::Unavailable);
  CHECK_EQ(platform::file_version("").state, platform::FileState::Unavailable);
  CHECK_EQ(platform::file_version(utf8(d / "missing") + std::string("\0x", 2)).state, platform::FileState::Unavailable);
  const std::string text = "new";
  CHECK_EQ(platform::save_file(utf8(d / "a.md"), 3, from(text), bad).error, platform::SaveError::Conflict);
  CHECK_EQ(entries(d), 0u);
}

#ifndef _WIN32
TEST(save_version_does_not_overwrite_dangling_link) {
  const auto d = fresh_dir("version-link");
  auto p = d / "a.md";
  auto missing = platform::file_version(utf8(p));
  fs::create_symlink("gone.md", p);
  CHECK_EQ(platform::file_version(utf8(p)).state, platform::FileState::Unavailable);
  const std::string text = "new";
  CHECK_EQ(platform::save_file(utf8(p), 3, from(text), missing).error, platform::SaveError::Conflict);
  CHECK(fs::is_symlink(p));
}
#endif

TEST(save_version_invalid_target_does_not_create_a_file) {
  auto d = fresh_dir("version-not-file");
  put(d / "regular", "base");
  for (const auto* name : {"absent/", "absent/.", "absent/..", "absent/child", "regular/child"}) {
    auto path = utf8(d) + "/" + name;
    CHECK_EQ(platform::file_version(path).state, platform::FileState::Unavailable);
    bool called = false;
    auto r = platform::save_file(path, 1, [&](uint64_t, std::span<char> out) {
      called = true;
      out.front() = 'z';
      return true;
    }, platform::FileVersion{platform::FileState::Missing});
    CHECK_EQ(r.error, platform::SaveError::Conflict);
    CHECK(!called);
  }
  CHECK_EQ(entries(d), 1u);
  CHECK_EQ(slurp(d / "regular"), "base");
}

#ifndef _WIN32
TEST(save_version_relink_to_original_inode_preserves_link) {
  const auto d = fresh_dir("version-relink");
  const auto p = d / "a";
  put(p, "base");
  auto r = platform::save_file(utf8(p), 1, [&](uint64_t, std::span<char> out) {
    fs::rename(p, d / "b");
    fs::create_symlink("b", p);
    out.front() = 'z';
    return true;
  }, platform::file_version(utf8(p)));
  CHECK_EQ(r.error, platform::SaveError::Conflict);
  CHECK(fs::is_symlink(p));
  CHECK_EQ(slurp(p), "base");
  CHECK_EQ(entries(d), 2u);
  const std::string next = "next";
  CHECK_EQ(platform::save_file(utf8(p), 4, from(next), platform::file_version(utf8(p))).error,
           platform::SaveError::None);
  CHECK(fs::is_symlink(p));
  CHECK_EQ(slurp(d / "b"), next);
}

#endif

TEST(save_version_moved_parent_cleans_its_own_temp) {
  for (bool exists : {true, false}) {
    const auto d = fresh_dir(exists ? "version-parent" : "version-new-parent");
    fs::create_directory(d / "dir");
    auto p = d / "dir" / "a";
    bool moved = false;
    if (exists) put(p, "base");
    auto r = platform::save_file(utf8(p), 1, [&](uint64_t, std::span<char> out) {
      std::error_code ec;
      fs::rename(d / "dir", d / "moved", ec);
      moved = !ec;
      if (moved) fs::create_directory(d / "dir");
      out.front() = 'z';
      return true;
    }, platform::file_version(utf8(p)));
#ifdef _WIN32
    if (!moved) {  // a non-delete-shared directory handle can prevent the rename
      CHECK_EQ(r.error, platform::SaveError::None);
      CHECK_EQ(slurp(p), "z");
      CHECK_EQ(entries(d / "dir"), 1u);
      continue;
    }
#endif
    CHECK(moved);
    CHECK_EQ(r.error, platform::SaveError::Conflict);
    CHECK_EQ(entries(d / "dir"), 0u);
    CHECK_EQ(entries(d / "moved"), exists ? 1u : 0u);
    if (exists) CHECK_EQ(slurp(d / "moved" / "a"), "base");
  }
}

TEST(save_version_moved_ancestor_does_not_leave_private_bytes) {
  auto d = fresh_dir("version-ancestor");
  fs::create_directories(d / "dir" / "nested");
  const auto p = d / "dir" / "nested" / "a";
  put(p, "original");
  bool moved = false;
  const auto r = platform::save_file(utf8(p), 4, [&](uint64_t, std::span<char> out) {
    std::fill(out.begin(), out.end(), 'A');
    std::error_code ec;
    fs::rename(d / "dir", d / "moved", ec);
    moved = !ec;
    return true;
  }, platform::file_version(utf8(p)));
  CHECK_EQ(r.error, moved ? platform::SaveError::Conflict : platform::SaveError::None);
  const auto where = d / (moved ? "moved" : "dir") / "nested";
  CHECK_EQ(entries(where), 1u);
  CHECK_EQ(slurp(where / "a"), moved ? "original" : "AAAA");
  fs::rename(where.parent_path(), d / "after-save");  // all directory handles released
}

TEST(save_version_conditional_long_chinese_path) {
  const auto root = mt::fixtures.root() / "markdow-save-version-long";
  auto d = root;
  for (int i = 0; i < 6; ++i) d /= std::string(45, 'a');
  const auto target = utf8(d / u8"中文.md");
  const auto cleanup = [&] {
#ifdef _WIN32
    // MinGW's recursive iterator fails at MAX_PATH. Remove this known fixture bottom-up.
    ::DeleteFileW(platform::win32::to_win_path(target).c_str());
    for (auto path = d; path != root; path = path.parent_path())
      ::RemoveDirectoryW(platform::win32::to_win_path(utf8(path)).c_str());
    fs::remove(root);
#else
    fs::remove_all(root);
#endif
  };
  cleanup();
  CHECK(platform::make_dirs(utf8(d)));
  const std::string first = "v1", second = "v2";
  const auto v = platform::file_version(target);
  CHECK_EQ(v.state, platform::FileState::Missing);
  CHECK_EQ(platform::save_file(target, 2, from(first), v).error, platform::SaveError::None);
  const auto current = platform::file_version(target);
  CHECK_EQ(current.state, platform::FileState::Present);
  CHECK_EQ(platform::save_file(target, 2, from(second), current).error, platform::SaveError::None);
  auto src = platform::open_file_source(target);
  std::string data(2, ' ');
  CHECK(src && src->read_at(0, data));
  CHECK_EQ(data, second);
  src.reset();
  cleanup();
}

TEST(read_exact_failed_second_save_chunk_preserves_target_and_history) {
  struct Source final : ByteSource {
    uint64_t size() const override { return (1u << 20) + 100; }
    bool read_at(uint64_t offset, std::span<char> out) const override {
      if (fail && offset >= (1u << 20)) return false;
      std::fill(out.begin(), out.end(), 'x');
      return true;
    }
    bool fail = false;
  };
  auto src = std::make_shared<Source>();
  PieceTree tree;
  CHECK(tree.load(src));
  CHECK_EQ(tree.replace(tree.size(), tree.size(), "!"), EditStatus::Ok);
  const auto d = fresh_dir("exact");
  const auto p = d / "target.md";
  put(p, "destination");
  const auto version = platform::file_version(utf8(p));
  int chunks = 0;
  const auto read = [&](uint64_t off, std::span<char> out) {
    ++chunks;
    return tree.read_exact(off, out);
  };
  src->fail = true;
  const auto result = platform::save_file(utf8(p), tree.size(), read, version);
  CHECK_EQ(chunks, 2);
  CHECK_EQ(result.error, platform::SaveError::Read);
  CHECK_EQ(slurp(p), "destination");
  CHECK_EQ(entries(d), 1u);
  src->fail = false;
  CHECK_EQ(tree.undo(), EditStatus::Ok);
  CHECK_EQ(tree.size(), src->size());
  CHECK_EQ(tree.redo(), EditStatus::Ok);
  CHECK_EQ(platform::save_file(utf8(p), tree.size(), read, version).error, platform::SaveError::None);
  CHECK_EQ(slurp(p), std::string(src->size(), 'x') + "!");
  CHECK_EQ(entries(d), 1u);
}

TEST(verified_version_requires_exact_result_including_the_last_block) {
  const auto d = fresh_dir("verify-bytes");
  const auto p = d / "a.md";
  const auto path = utf8(p);
  PieceTree tree;
  CHECK(tree.load(memory_source("")));
  CHECK_EQ(verified_version(path, tree).state, platform::FileState::Unavailable);
  put(p, "");
  CHECK_EQ(verified_version(path, tree), platform::file_version(path));
  const std::string text = std::string((1u << 20) - 1, 'x') + "中\r\nend";
  CHECK(tree.load(memory_source(text)));
  CHECK_EQ(verified_version(path, tree).state, platform::FileState::Unavailable);
  put(p, text);
  CHECK_EQ(verified_version(path, tree), platform::file_version(path));
  CHECK_EQ(tree.replace(tree.size() - 1, tree.size(), "X"), EditStatus::Ok);
  CHECK_EQ(verified_version(path, tree).state, platform::FileState::Unavailable);
  CHECK_EQ(tree.undo(), EditStatus::Ok);
  CHECK_EQ(verified_version(path, tree), platform::file_version(path));
}

TEST(verified_version_refuses_unreadable_memory_source) {
  struct Source final : ByteSource {
    uint64_t size() const override { return 4; }
    bool read_at(uint64_t, std::span<char> out) const override {
      std::fill(out.begin(), out.end(), '\0');
      return !failed;
    }
    bool failed = false;
  };
  const auto d = fresh_dir("verify-read");
  const auto p = d / "a.md";
  put(p, std::string(4, '\0'));
  auto source = std::make_shared<Source>();
  PieceTree tree;
  CHECK(tree.load(source));
  source->failed = true;
  CHECK_EQ(verified_version(utf8(p), tree).state, platform::FileState::Unavailable);
  source->failed = false;
  CHECK_EQ(verified_version(utf8(p), tree), platform::file_version(utf8(p)));
}
