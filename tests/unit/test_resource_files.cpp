#include "markdown/resources.hpp"
#include "platform/platform.hpp"
#include "test.hpp"
#include "test_temp.hpp"

#include <filesystem>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#include "platform/win32/win_path.hpp"
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace markdow;
using platform::open_document_resource;
namespace fs = std::filesystem;

namespace {
std::string utf8(const fs::path& p) {
  auto u = p.u8string();
  return {u.begin(), u.end()};
}
bool matches(const std::shared_ptr<const ByteSource>& s, std::string_view expected) {
  if (!s || s->size() != expected.size()) return false;
  std::string bytes(expected.size(), '\0');
  return s->read_at(0, bytes) && bytes == expected && s->read_at(bytes.size(), {}) &&
         !s->read_at(bytes.size() + 1, {});
}
struct Files final : md::ImageAdapter {
  std::string document;
  uint64_t now_ms() const override { return 1; }
  std::expected<std::shared_ptr<const ByteSource>, md::ResourceError> open_local(
      std::string_view path) override {
    auto f = open_document_resource(document, path);
    if (!f) return std::unexpected(md::ResourceError::Unavailable);
    return f;
  }
  std::expected<md::Extent, md::ResourceError> inspect(md::Raster raster,
                                                       std::span<const char> bytes) override {
    CHECK(raster == md::Raster::Png && bytes.size() == 10 && bytes[8] == 0 && bytes[9] == 'x');
    return md::Extent{1, 1};
  }
  std::expected<size_t, md::ResourceError> decode(md::Raster, std::span<const char>, md::Extent,
                                                  std::span<uint32_t> out) override {
    out[0] = 0xff112233;
    return 1;
  }
};
}  // namespace

TEST(resource_files_parsed_document_and_binary_image) {
  auto root = mt::fixtures.root() / u8"中文 目录";
  fs::create_directories(root / u8"示例");
  auto doc = utf8(root / u8"📝.md");
  auto input = "[步骤](示例/第%20一.md#开始) ![图](示例/图.png)";
  CHECK(platform::write_file(doc, input));
  CHECK(platform::write_file(utf8(root / u8"示例/第 一.md"), "原文\r\n"));
  CHECK(platform::write_file(utf8(root / u8"示例/图.png"), std::string("\x89PNG\r\n\x1a\n\0x", 10)));
  auto source = platform::open_file_source(doc);
  CHECK(source);
  if (!source) return;
  std::atomic_bool stop{false};
  auto parsed = md::parse(*source, stop);
  CHECK(parsed);
  auto& d = parsed.document;
  Files files;
  files.document = doc;
  int found = 0;
  for (size_t i = 0; i < d.nodes.size(); ++i) {
    if (d.nodes[i].kind == md::Kind::Link) {
      auto link = md::resolve_link(d, i, md::LinkAction::Activate, true);
      CHECK(link && link->kind == md::LinkKind::Markdown && link->anchor == "开始" &&
            matches(open_document_resource(doc, link->destination), "原文\r\n"));
      ++found;
    }
    if (d.nodes[i].kind == md::Kind::Image) {
      auto picture = md::load_image(d, i, &files, stop);
      CHECK(picture && picture->bgra == std::vector<uint32_t>{0xff112233});
      ++found;
    }
  }
  CHECK_EQ(found, 2);
}

TEST(resource_files_long_empty_and_replaced) {
  auto root = mt::fixtures.root() / "resource-long";
  std::string path;
  for (int i = 0; i < 6; ++i) path += std::string(50, 'a') + "/";
  CHECK(platform::make_dirs(utf8(root) + "/" + path));
  CHECK(platform::write_file(utf8(root) + "/" + path + "empty.md", ""));
  auto doc = utf8(root / "doc.md");
  CHECK(matches(open_document_resource(doc, path + "empty.md"), ""));
#ifdef _WIN32
  // MinGW's recursive iterator stops at MAX_PATH. Remove our known long names first.
  for (auto file = root / path / "empty.md"; file != root; file = file.parent_path())
    CHECK(fs::remove(platform::win32::to_win_path(utf8(file))));
#endif
  auto name = root / "note.md";
  CHECK(platform::write_file(utf8(name), "A"));
  auto a = open_document_resource(doc, "note.md");
  CHECK(matches(a, "A"));
  fs::rename(name, root / "previous.md");
  CHECK(platform::write_file(utf8(name), "B"));
  CHECK(matches(a, "A"));
  CHECK(matches(open_document_resource(doc, "note.md"), "B"));
}

TEST(resource_files_report_the_identity_of_the_opened_file) {
  auto root = mt::fixtures.root() / "resource-identity";
  fs::create_directories(root);
  CHECK(platform::write_file(utf8(root / "note.md"), "甲乙"));
  const auto doc = utf8(root / "doc.md");
  platform::FileVersion opened;
  const auto a = open_document_resource(doc, "note.md", &opened);
  CHECK(matches(a, "甲乙"));
  CHECK(opened.matches(platform::file_version(utf8(root / "note.md"))));
  CHECK_EQ(opened.size, 6u);
  // Once the name points at another file, only the handle keeps the identity that was checked.
  fs::rename(root / "note.md", root / "old.md");
  CHECK(platform::write_file(utf8(root / "note.md"), "丙"));
  CHECK(!opened.same_file(platform::file_version(utf8(root / "note.md"))));
  CHECK(opened.same_file(platform::file_version(utf8(root / "old.md"))));
  platform::FileVersion untouched;
  CHECK(!open_document_resource(doc, "missing.md", &untouched));
  CHECK(untouched.state == platform::FileState::Unavailable);
}

TEST(resource_files_only_normalized_inputs) {
  auto root = mt::fixtures.root() / "resource-input";
  fs::create_directories(root / "sub");
  auto doc = utf8(root / "current.md");
  CHECK(platform::write_file(utf8(root / "note.md"), "正本"));
  CHECK(platform::write_file(utf8(mt::fixtures.root() / "note.md"), "外部"));
  CHECK(platform::write_file(utf8(root / "sub/note.md"), "二"));
  for (auto path : {"", "sub", ".", "./note.md", "sub/../note.md", "sub//note.md", "../note.md", "/note.md",
                    "C:/note.md", "sub\\note.md", "sub/./note.md", "note.md/", "note.md.", "note.md ",
                    "note.md:stream", "//host/note.md", "missing.md", "\xff"})
    CHECK(!open_document_resource(doc, path));
  CHECK(!open_document_resource(doc, utf8(root / "note.md")));
  CHECK(!open_document_resource(doc, std::string("note.md\0x", 9)));
  CHECK(!open_document_resource(doc + std::string("\0x", 2), "note.md"));
  CHECK(!open_document_resource(utf8(root) + "/sub/../doc.md", "note.md"));
  for (auto d : {"", "current.md", "relative/a.md", "C:doc.md", "//host/share/doc.md"})
    CHECK(!open_document_resource(d, "note.md"));
  CHECK(matches(platform::open_file_source("note.md"), "外部"));
  CHECK(!open_document_resource("doc.md", "note.md"));
  CHECK(!fs::exists(root / "missing.md"));
  CHECK(matches(open_document_resource(doc, "note.md"), "正本"));
}

TEST(resource_files_actual_unreadable_or_linked) {
  auto root = mt::fixtures.root() / "resource-linked";
  fs::create_directories(root / "sub");
  auto doc = utf8(root / "doc.md");
  auto name = root / "sub/note.md";
  CHECK(platform::write_file(utf8(name), "原文"));
  auto read = [&] { return open_document_resource(doc, "sub/note.md"); };
  CHECK(matches(read(), "原文"));
  fs::create_hard_link(name, root / "other.md");
  CHECK(!read());
  CHECK(!open_document_resource(doc, "other.md"));
  fs::remove(root / "other.md");
#ifdef _WIN32
  HANDLE blocked =
      CreateFileW(name.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(blocked != INVALID_HANDLE_VALUE);
  CHECK(!read());
  if (blocked != INVALID_HANDLE_VALUE) CloseHandle(blocked);
#else
  fs::create_symlink(name, root / "link.md");
  fs::create_directory_symlink(root / "sub", root / "alias");
  CHECK(matches(platform::open_file_source(utf8(root / "link.md")), "原文"));
  CHECK(matches(platform::open_file_source(utf8(root / "alias/note.md")), "原文"));
  CHECK(!open_document_resource(doc, "link.md"));
  CHECK(!open_document_resource(doc, "alias/note.md"));
  CHECK(!open_document_resource(utf8(root / "alias/doc.md"), "note.md"));
  CHECK(::mkfifo((root / "pipe.md").c_str(), 0600) == 0);
  CHECK(!open_document_resource(doc, "pipe.md"));
  if (::geteuid() != 0) {
    fs::permissions(name, fs::perms::none);
    CHECK(!read());
    fs::permissions(name, fs::perms::owner_all);
  }
#endif
  CHECK(matches(read(), "原文"));
}
