#include "editor/document_open.hpp"

#include <chrono>
#include <fstream>

#include "buffer/piece_tree.hpp"
#include "test.hpp"
#include "test_temp.hpp"

using namespace markdow;
namespace {
using O = OpenState;
using E = TextInputError;
constexpr uint64_t block = 65536;
constexpr uint64_t budget = 8u << 20;

std::string file(const std::string& bytes) {
  static int id = 0;
  const auto path = (mt::fixtures.root() / ("candidate-" + std::to_string(++id) + ".md")).string();
  CHECK(platform::write_file(path, bytes));
  return path;
}

Editor edited() {
  Editor e([] { return std::make_unique<PieceTree>(); });
  CHECK(e.open(memory_source("old")));
  CHECK(e.insert("A") == EditResult::Ok);
  CHECK(e.insert("B") == EditResult::Ok);
  CHECK(e.undo());
  e.set_caret(3, true);
  return e;
}

void unchanged(Editor& e, uint64_t revision) {
  CHECK(e.revision() == revision && e.dirty());
  CHECK(e.anchor() == 1 && e.caret() == 3 && e.selected_text() == "ol");
  CHECK(e.buffer().read(0, e.buffer().size()) == "Aold");
  CHECK(e.redo() && e.buffer().read(0, e.buffer().size()) == "ABold");
  CHECK(e.undo() && e.undo() && !e.dirty());
}

bool until(auto predicate) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(8);
  while (!predicate()) {
    if (std::chrono::steady_clock::now() >= end) return false;
    std::this_thread::yield();
  }
  return true;
}

OpenResult collect(DocumentOpen& job) {
  CHECK(until([&] { return job.ready(); }));
  const auto r = job.poll();
  CHECK(job.poll().state == O::Consumed && !job.preview());
  return r;
}

struct Observations {
  std::atomic_bool paused{}, resume{};
  bool pause = false, fail = false;
  std::atomic_uint64_t bytes{};
  std::thread::id reader;
  std::weak_ptr<const ByteSource> live;
};

struct Observed final : ByteSource {
  Observed(std::shared_ptr<const ByteSource> text, Observations& obs) : src(std::move(text)), log(obs) {}
  std::shared_ptr<const ByteSource> src;
  Observations& log;
  uint64_t size() const override { return src->size(); }
  bool read_at(uint64_t at, std::span<char> out) const override {
    log.reader = std::this_thread::get_id();
    if (at != log.bytes || out.empty() || out.size() > block) return false;
    if (at == block) {
      if (log.pause) {
        log.paused = true;
        if (!until([&] { return log.resume.load(); })) return false;
      }
      if (log.fail) return false;
    }
    log.bytes += out.size();
    return src->read_at(at, out);
  }
};

DocumentOpen::Opener watch(Observations& log) {
  return [&](const std::string& path) {
    auto src = std::make_shared<Observed>(platform::open_file_source(path), log);
    log.live = src;
    return src;
  };
}
}  // namespace

TEST(document_open_preview_precedes_full_scan_and_obeys_boundaries) {
  for (const std::string end : {"猫", "🙂", "\r\n"}) {
    const std::string prefix(block - 1, 'x');
    const std::string text = prefix + end + std::string(2u << 20, 'y') + "\n";
    const auto path = file(text);
    auto e = edited();
    auto revision = e.revision();
    Observations log;
    log.pause = true;
    DocumentOpen job(e, path, budget, watch(log));
    CHECK(until([&] { return log.paused || job.ready(); }));
    auto preview = job.preview();
    CHECK(log.paused && log.bytes == block && log.reader != std::this_thread::get_id());
    CHECK(preview && *preview == prefix);
    CHECK(job.poll().state == O::Working && e.revision() == revision && e.selected_text() == "ol");
    log.resume = true;
    const auto r = collect(job);
    CHECK(r.state == O::Opened && r.version.matches(platform::file_version(path)));
    CHECK(log.bytes == text.size() && log.live.expired());
    CHECK(preview && *preview == prefix);
    CHECK(e.revision() > revision && !e.dirty() && !e.has_selection() && !e.undo() && !e.redo());
    CHECK(platform::write_file(path, "truncated"));
    CHECK(e.buffer().read(0, e.buffer().size()) == text);
    CHECK(e.buffer().line_count() == (end == "\r\n" ? 3u : 2u));
    CHECK(e.goto_line(e.buffer().line_count()) && e.caret() == text.size());
    CHECK(e.line_ending() == (end == "\r\n" ? LineEnding::CrLf : LineEnding::Lf));
    CHECK(e.insert("尾") == EditResult::Ok);
    auto snap = e.snapshot(budget, r.version);
    std::string actual(text.size() + 3, ' ');
    CHECK(snap && snap->bytes().source->read_at(0, actual) && actual == text + "尾");
    CHECK(e.undo() && !e.dirty());
  }
}

TEST(document_open_small_empty_signature_and_stale_snapshot) {
  for (std::string text : {"", "x", "\xef\xbb\xbf中\r\nx"}) {
    auto e = edited();
    auto old = e.snapshot(budget, {});
    DocumentOpen job(e, file(text), budget);
    auto r = collect(job);
    CHECK(r.state == O::Opened && e.buffer().read(0, e.buffer().size()) == text);
    CHECK(e.caret() == (text.size() > 1 ? 3u : 0u));
    CHECK(old && !e.is_current(*old, {}) && !e.snapshot(budget, {}));
    old = std::unexpected(SnapshotError::Busy);
    CHECK(e.snapshot(budget, r.version));
  }
}

TEST(document_open_bad_tail_and_invalid_head_keep_history) {
  auto verify = [](const std::string& text, E error, uint64_t offset) {
    auto e = edited();
    auto revision = e.revision();
    DocumentOpen job(e, file(text), budget);
    CHECK(until([&] { return job.ready(); }));
    if (offset == 0) CHECK(!job.preview());
    const auto r = collect(job);
    CHECK(r.state == O::InvalidText && r.input.error == error && r.input.offset == offset);
    unchanged(e, revision);
  };
  const std::string long_line(17 * block - 1, 'x');
  verify(long_line + "\xf0\x9f", E::InvalidUtf8, long_line.size());
  verify(long_line + "\xe2!!", E::InvalidUtf8, long_line.size());
  verify(long_line + '\0', E::Binary, long_line.size());
  verify("\xff\xfe", E::UnsupportedEncoding, 0);
  verify(std::string("\0\0\xfe\xff", 4), E::UnsupportedEncoding, 0);
}

TEST(document_open_errors_and_limits_never_fall_back) {
  const auto path = file(std::string(20 * block, 'x'));
  for (auto error : {O::BudgetExceeded, O::ReadFailed, O::Unavailable, O::Failed}) {
    auto e = edited();
    auto revision = e.revision();
    Observations log;
    log.fail = true;
    auto open = watch(log);
    if (error == O::Failed)
      open = [](const std::string&) -> std::shared_ptr<const ByteSource> { throw std::bad_alloc(); };
    DocumentOpen job(e, error == O::Unavailable ? path + ".missing" : path,
                     error == O::BudgetExceeded ? 1 : budget, open);
    const auto r = collect(job);
    CHECK(r.state == error && log.live.expired());
    if (error == O::ReadFailed) CHECK(r.input.error == E::ReadFailed && r.input.offset == block);
    if (error == O::BudgetExceeded) CHECK(log.bytes == 0);
    unchanged(e, revision);
  }
}

TEST(document_open_cancel_while_reading_after_ready_and_on_close) {
  const auto path = file(std::string(21 * block, 'p'));
  for (unsigned mode = 0; mode < 3; ++mode) {
    auto e = edited();
    const auto revision = e.revision();
    Observations log;
    log.pause = mode == 0;
    {
      DocumentOpen job(e, path, budget, watch(log));
      if (mode != 2) {
        CHECK(until([&] { return log.paused || job.ready(); }));
        job.cancel();
        log.resume = true;
        CHECK(!job.preview());
        CHECK(collect(job).state == O::Cancelled);
        if (mode == 0) CHECK(log.bytes == 2 * block);
        else CHECK(log.bytes == 21 * block);
      }
    }
    CHECK(log.live.expired());
    unchanged(e, revision);
  }
}

TEST(document_open_rejects_edited_reverted_or_replaced_document) {
  for (int mode = 0; mode < 5; ++mode) {
    const auto path = file(std::string(18 * block, 'a'));
    auto e = edited();
    auto revision = e.revision();
    DocumentOpen job(e, path, budget);
    CHECK(until([&] { return job.ready(); }));
    if (mode == 0) {
      CHECK(e.insert("X") == EditResult::Ok && e.undo());
      CHECK(collect(job).state == O::Stale);
      CHECK(e.buffer().read(0, 4) == "Aold" && e.dirty());
    } else {
      if (mode == 1) CHECK(platform::write_file(path, "short"));
      if (mode == 2) CHECK(std::filesystem::remove(path));
      if (mode == 3) {
        auto saved = platform::save_file(path, 18 * block, [](uint64_t, std::span<char> out) {
          std::fill(out.begin(), out.end(), 'b');
          return true;
        });
        CHECK(saved.error == platform::SaveError::None);
      }
      if (mode == 4) {
        std::ofstream(path, std::ios::app | std::ios::binary) << 'x';
      }
      CHECK(!job.preview());
      CHECK(collect(job).state == O::Changed);
      unchanged(e, revision);
    }
  }
}

TEST(document_open_changed_during_copy_drops_preview_and_preserves_history) {
  auto path = file(std::string(19 * block, 'q'));
  auto e = edited();
  const auto revision = e.revision();
  Observations log;
  log.pause = true;
  DocumentOpen job(e, path, budget, watch(log));
  CHECK(until([&] { return log.paused || job.ready(); }));
  CHECK(job.preview());
  // The platform test writer requests exclusive access on Windows. Keep the reader open.
  const auto before = platform::file_version(path);
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << "changed";
  out.close();
  CHECK(out.good());
  const auto after = platform::file_version(path);
  CHECK(before.same_file(after) && before.size == 19 * block && after.size == 7);
  std::string actual(7, ' ');
  const auto disk = platform::open_file_source(path);
  CHECK(disk && disk->read_at(0, actual) && actual == "changed");
  CHECK(!job.preview());
  log.resume = true;
  CHECK(collect(job).state == O::Changed && log.live.expired());
  unchanged(e, revision);
}
