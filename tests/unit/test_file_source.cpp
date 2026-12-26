// Spec B2: posix file byte source (L1).
#include <filesystem>
#include <fstream>
#include <type_traits>

#include "buffer/docgen.hpp"
#include "buffer/flat_buffer.hpp"
#include "buffer/piece_tree.hpp"
#include "editor/document_source.hpp"
#include "editor/editor.hpp"
#include "platform/platform.hpp"
#include "test.hpp"
#include "test_temp.hpp"
#ifdef _WIN32
#include "platform/win32/win_path.hpp"
#endif

using namespace markdow;

namespace {
std::string temp_file(const std::string& name, const std::string& bytes) {
  const auto p = mt::fixtures.root() / ("markdow-unit-" + name);
  std::ofstream(p, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  return p.string();
}

std::string read_str(const ByteSource& s, uint64_t off, size_t n, bool* ok) {
  std::string out(n, '\0');
  *ok = s.read_at(off, std::span<char>(out.data(), out.size()));
  return out;
}
}  // namespace

TEST(draft_source_session_is_unique_and_handle_is_movable) {
  using platform::DraftFile;
  CHECK(!std::is_copy_constructible_v<DraftFile>);
  CHECK(!std::is_copy_assignable_v<DraftFile>);
  CHECK(std::is_move_constructible_v<DraftFile::Handle>);
  CHECK(std::is_move_assignable_v<DraftFile::Handle>);
}

TEST(file_source_matches_bytes) {
  const std::string doc = bench::generate_document(65536, 3);
  const auto s = platform::open_file_source(temp_file("match", doc));
  CHECK(s != nullptr);
  if (!s) return;
  CHECK_EQ(s->size(), doc.size());
  bool ok = false;
  CHECK(read_str(*s, 1000, 5000, &ok) == doc.substr(1000, 5000));
  CHECK(ok);
}

TEST(file_source_reads_large_span) {
  const std::string doc = bench::generate_document(3u << 20, 3);
  const auto s = platform::open_file_source(temp_file("large", doc));
  CHECK(s != nullptr);
  if (!s) return;
  bool ok = false;
  CHECK(read_str(*s, 0, doc.size(), &ok) == doc);
  CHECK(ok);
}

TEST(file_source_missing_path) {
  CHECK(platform::open_file_source("/nonexistent/markdow-unit/none.md") == nullptr);
}

TEST(file_source_out_of_range) {
  const auto s = platform::open_file_source(temp_file("oor", "abc"));
  CHECK(s != nullptr);
  if (!s) return;
  bool ok = true;
  read_str(*s, 3, 1, &ok);
  CHECK(!ok);
}

TEST(file_source_empty_file) {
  const auto s = platform::open_file_source(temp_file("empty", ""));
  CHECK(s != nullptr);
  if (!s) return;
  CHECK_EQ(s->size(), 0u);
  FlatBuffer b;
  CHECK(b.load(s));
  CHECK_EQ(b.line_count(), 1u);
}

namespace {
// UTF-8 form of a filesystem path (path::string() is lossy for CJK on Windows).
std::string utf8(const std::filesystem::path& p) {
  const std::u8string u = p.u8string();
  return std::string(u.begin(), u.end());
}
}  // namespace

// Spec MKD-47 W6: CJK names and paths over MAX_PATH (260) open on every backend.
TEST(file_source_unicode_and_long_path) {
  const auto base = mt::fixtures.root() / std::filesystem::path(u8"markdow-unit-中文目录");
  auto dir = base;
#ifdef _WIN32  // the library passes paths on as they are, and Windows itself, unlike Wine, then ends them at MAX_PATH
  const auto raw = [](const std::filesystem::path& p) { return std::filesystem::path(platform::win32::to_win_path(utf8(p))); };
#else
  const auto raw = [](const std::filesystem::path& p) { return p; };
#endif
  std::filesystem::create_directory(raw(dir));
  for (int i = 0; i < 6; ++i) std::filesystem::create_directory(raw(dir /= std::string(50, static_cast<char>('a' + i))));
  const auto file = dir / std::filesystem::path(u8"笔记 📝.md");
  const std::string bytes = "# 标题\nbody\n";
  std::ofstream(raw(file), std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  const std::string path = utf8(file);
  CHECK(path.size() > 300);
  auto s = platform::open_file_source(path);
  CHECK(s != nullptr);
  if (s) {
    bool ok = false;
    CHECK(read_str(*s, 0, bytes.size(), &ok) == bytes);
    CHECK(ok);
  }
  s.reset();
#ifdef _WIN32
  // MinGW's recursive iterator cannot descend beyond MAX_PATH. Remove known paths bottom-up.
  CHECK(std::filesystem::remove(platform::win32::to_win_path(path)));
  for (auto p = dir; p != base; p = p.parent_path())
    CHECK(std::filesystem::remove(platform::win32::to_win_path(utf8(p))));
  CHECK(std::filesystem::remove(base));
#else
  std::filesystem::remove_all(base);
#endif
}

TEST(file_source_rejects_directory) {
  CHECK(platform::open_file_source(utf8(mt::fixtures.root())) == nullptr);
}

TEST(stable_source_temporary_copy_is_bounded_and_rejects_failed_input) {
  struct Synthetic final : ByteSource {
    uint64_t size() const override { return (2u << 20) + 31; }
    bool read_at(uint64_t offset, std::span<char> out) const override {
      if (out.size() > (1u << 20) || (fail && offset >= (1u << 20))) return false;
      for (auto& c : out) c = static_cast<char>(offset++ % 251);
      return true;
    }
    bool fail = false;
  } input;
  auto empty = platform::temporary_copy(*memory_source(""));
  CHECK(empty && empty->size() == 0 && empty->read_at(0, {}));
  auto copy = platform::temporary_copy(input);
  CHECK(copy && copy->size() == input.size());
  if (copy) {
    std::string expected(53, ' '), actual = expected;
    for (auto off : {input.size() - 53, uint64_t{0}, uint64_t{1048574}}) {
      CHECK(input.read_at(off, expected));
      CHECK(copy->read_at(off, actual));
      CHECK_EQ(actual, expected);
    }
    CHECK(!copy->read_at(UINT64_MAX, actual));
    CHECK(!copy->read_at(copy->size() - 1, actual));
    CHECK(copy->read_at(copy->size(), {}));
  }
  input.fail = true;
  CHECK(platform::temporary_copy(input) == nullptr);
}

TEST(stable_source_external_changes_leave_original_edits_and_undo_intact) {
  for (const size_t n : {8u, (1u << 20) - 1, (2u << 20) + 17}) {
    const auto path = temp_file("stable.md", std::string(n, 'x') + "中\r\nend");
    const std::string original = std::string(n, 'x') + "中\r\nend";
    const auto version = platform::file_version(path);
    auto doc = open_document_source(path);
    CHECK(doc.source && doc.error == SourceError::None);
    if (!doc.source) continue;
    CHECK_EQ(doc.version, version);
    Editor ed([] { return std::make_unique<PieceTree>(); });
    CHECK(ed.open(doc.source));
    CHECK_EQ(ed.insert("!"), EditResult::Ok);
    const auto check = [&] {
      std::string bytes(original.size(), '?');
      CHECK(doc.source->read_at(0, bytes));
      CHECK_EQ(bytes, original);
      CHECK_EQ(ed.buffer().read(0, ed.buffer().size()), "!" + original);
      CHECK(ed.dirty());
    };
    CHECK(platform::write_file(path, std::string(original.size(), 'y')));
    check();
    CHECK(platform::write_file(path, "ext"));
    check();
    const std::string replacement = "new";
    const auto r = platform::save_file(path, replacement.size(), [&](uint64_t, std::span<char> out) {
      std::copy(replacement.begin(), replacement.end(), out.begin());
      return true;
    });
    CHECK_EQ(r.error, platform::SaveError::None);
    check();
    CHECK(std::filesystem::remove(path));
    check();
    CHECK(ed.undo());
    CHECK_EQ(ed.buffer().read(0, ed.buffer().size()), original);
    CHECK(ed.redo());
    check();
    auto missing = open_document_source(path);
    CHECK(!missing.source && missing.error == SourceError::Unavailable);
  }
}

TEST(snapshot_keeps_stable_disk_source_after_external_truncation) {
  const std::string original = std::string(2u << 20, 'A') + "中\r\n";
  const auto path = temp_file("snapshot.md", original);
  auto doc = open_document_source(path);
  CHECK(doc.source);
  if (!doc.source) return;
  PieceTree t;
  CHECK(t.load(std::move(doc.source)));
  CHECK_EQ(t.replace(65535, 65537, "xyz"), EditStatus::Ok);
  auto snap = t.snapshot(4096);
  CHECK(snap && snap->source);
  CHECK(t.load(memory_source("")));
  CHECK(platform::write_file(path, "external"));
  CHECK(std::filesystem::remove(path));
  if (!snap || !snap->source) return;
  std::string bytes(original.size() + 1, '?');
  CHECK(snap->source->read_at(0, bytes));
  CHECK_EQ(bytes, original.substr(0, 65535) + "xyz" + original.substr(65537));
}

TEST(editor_snapshot_requires_matching_disk_and_live_editor) {
  const auto path = temp_file("editor-snapshot.md", "source");
  auto doc = open_document_source(path);
  CHECK(doc.source);
  if (!doc.source) return;
  Editor e([] { return std::make_unique<PieceTree>(); });
  CHECK(e.open(std::move(doc.source)));
  CHECK_EQ(e.insert("x"), EditResult::Ok);
  auto snap = e.snapshot(512, doc.version);
  CHECK(snap);
  if (!snap) return;
  CHECK_EQ(snap->disk(), doc.version);
  CHECK(e.is_current(*snap, platform::file_version(path)));
  CHECK(!e.is_current(*snap, std::nullopt));
  CHECK(!e.is_current(*snap, platform::FileVersion{}));
  auto other = doc.version;
  ++other.modified;
  CHECK(!e.is_current(*snap, other));
  other = doc.version;
  ++other.file;
  CHECK(!e.is_current(*snap, other));
  other = doc.version;
  ++other.volume;
  CHECK(!e.is_current(*snap, other));
  CHECK(platform::write_file(path, "source\nmore"));
  CHECK(!e.is_current(*snap, platform::file_version(path)));
  CHECK(platform::write_file(path, "s"));
  CHECK(!e.is_current(*snap, platform::file_version(path)));
  const auto replacement = memory_source("source");
  auto result = platform::save_file(path, 6, [&](uint64_t at, std::span<char> out) {
    return replacement->read_at(at, out);
  });
  CHECK_EQ(result.error, platform::SaveError::None);
  CHECK(!e.is_current(*snap, platform::file_version(path)));
  CHECK(std::filesystem::remove(path));
  CHECK(!e.is_current(*snap, platform::file_version(path)));
  CHECK(e.undo());
  CHECK(!e.is_current(*snap, doc.version));
  std::string bytes(7, '?');
  CHECK(snap->bytes().source->read_at(0, bytes));
  CHECK_EQ(bytes, "xsource");
  CHECK_EQ(e.buffer().read(0, 6), "source");
}
