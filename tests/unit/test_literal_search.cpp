#include "editor/document_tasks.hpp"

#include <chrono>
#include <thread>

#include "buffer/piece_tree.hpp"
#include "test.hpp"

using namespace markdow;
namespace {
using F = FindState;
using S = TaskState;
constexpr uint64_t chunk = 65536;

struct Probe final : ByteSource {
  uint64_t length = 3 * chunk;
  uint64_t hit = 0;
  mutable size_t reads = 0;
  size_t fail_on = 0;
  std::atomic_bool* interrupt = nullptr;
  uint64_t size() const override { return length; }
  bool read_at(uint64_t pos, std::span<char> bytes) const override {
    CHECK(bytes.size() <= chunk && pos <= length && bytes.size() <= length - pos);
    if (++reads == fail_on || reads > 8) return false;
    std::fill(bytes.begin(), bytes.end(), 'x');
    if (pos <= hit && hit - pos < bytes.size()) bytes[hit - pos] = 'y';
    if (interrupt) *interrupt = true;
    return true;
  }
};

bool finish(DocumentTasks& tasks) {
  auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!tasks.ready()) {
    if (std::chrono::steady_clock::now() >= until) return false;
    std::this_thread::yield();
  }
  return true;
}

bool start(DocumentTasks& tasks) {
  return tasks.pump(false, {}).state == S::Started && finish(tasks);
}
}  // namespace

TEST(literal_search_direction_overlap_wrap_and_bom) {
  const std::string bom = "\xef\xbb\xbf";
  auto src = memory_source(bom + "aBaBa" + bom + "Å");
  auto check = [&](FindOrigin origin, std::string_view needle, bool forward, uint64_t at) {
    const auto result = find_literal(*src, origin, needle, false, forward, {});
    CHECK(result.state == F::Found && result.offset == at);
  };
  check({3, 3, 6}, "aba", true, 5);
  check({3, 6, 3}, "aba", false, 5);
  check({3, 4, 4}, "aba", false, 3);
  check({3, 4, 4}, "aBaBa", true, 3);
  check({3, 3, 3}, bom, true, 8);
  CHECK(find_literal(*src, {3, 3, 3}, "å", false, true, {}).state == F::NotFound);
  CHECK(find_literal(*src, {3, 3, 3}, "aba", true, true, {}).state == F::NotFound);
  CHECK(find_literal(*src, {3, 3, 3}, "\x80", false, true, {}).state == F::Invalid);
}

TEST(literal_search_cross_chunk_utf8_crlf_and_long_prefix) {
  for (bool forward : {true, false}) {
    const std::string pad(chunk - 1, 'x');
    for (std::string needle : {"中🙂", "\r\n"}) {
      auto src = memory_source(pad + needle + pad);
      const auto pos = forward ? 0 : src->size();
      auto r = find_literal(*src, {0, pos, pos}, needle, true, forward, {});
      CHECK(r.state == F::Found && r.offset == pad.size());
      if (needle == "\r\n") {
        for (auto half : {"\r", "\n", "x\r", "\nx"})
          CHECK(find_literal(*src, {0, pos, pos}, half, true, forward, {}).state == F::NotFound);
      }
    }
    auto src = memory_source(pad + pad + "a" + pad + pad);
    const auto pos = forward ? 0 : src->size();
    auto r = find_literal(*src, {0, pos, pos}, pad + "a" + pad, true, forward, {});
    CHECK(r.state == F::Found && r.offset == pad.size());
  }
}

TEST(literal_search_nearby_hit_above_four_gib) {
  for (bool forward : {true, false}) {
    Probe p;
    p.length = (5ull << 30) + 1;
    p.hit = p.length - 2;
    const auto pos = forward ? p.hit - 4 : p.length;
    const auto r = find_literal(p, {0, pos, pos}, "xyx", true, forward, {});
    CHECK(r.state == F::Found && r.offset == p.hit - 1 && p.reads == 1);
  }
}

TEST(literal_search_stop_before_and_during_reads_and_failures) {
  Probe p;
  std::atomic_bool stop = true;
  CHECK(find_literal(p, {}, "y", true, true, stop).state == F::Cancelled && !p.reads);
  stop = false;
  p.interrupt = &stop;
  CHECK(find_literal(p, {}, "y", true, true, stop).state == F::Cancelled && p.reads == 1);
  p.interrupt = nullptr;
  stop = false;
  p.fail_on = 3;
  CHECK(find_literal(p, {}, "z", true, true, stop).state == F::ReadFailed && p.reads == 3);
}

TEST(literal_search_task_owns_query_and_publishes_on_editor_thread) {
  Editor e([] { return std::make_unique<PieceTree>(); });
  CHECK(e.open(memory_source("abc 猫 aBc")));
  e.move_doc_end(false);
  CHECK(e.insert("🙂") == EditResult::Ok);
  e.move_doc_start(false);
  auto rev = e.revision();
  auto owner = std::this_thread::get_id();
  std::vector<F> seen;
  auto done = [&](F state) noexcept {
    CHECK(std::this_thread::get_id() == owner);
    seen.push_back(state);
  };
  DocumentTasks tasks(e, chunk);
  std::string word = "猫";
  CHECK(tasks.request_find({}, word, false, true, done));
  word = "abc";
  CHECK(start(tasks));
  CHECK(tasks.pump(true, {}).state == S::Deferred && seen.empty() && !e.has_selection());
  CHECK(tasks.pump(false, {}).state == S::Published && seen == std::vector{F::Found});
  CHECK(e.selected_text() == "猫" && e.sel_start() == 4);
  CHECK(tasks.request_find({}, "missing", true, false, done) && start(tasks));
  CHECK(tasks.pump(false, {}).state == S::Published && (seen == std::vector{F::Found, F::NotFound}));
  CHECK(e.selected_text() == "猫" && e.revision() == rev && e.dirty());
  CHECK(e.undo() && !e.dirty() && e.buffer().read(0, e.buffer().size()) == "abc 猫 aBc");
}

TEST(literal_search_task_superseded_cancelled_moved_and_edited) {
  Editor e([] { return std::make_unique<PieceTree>(); });
  CHECK(e.open(memory_source("abc abc")));
  std::vector<F> seen;
  auto done = [&](F state) noexcept { seen.push_back(state); };
  DocumentTasks tasks(e, chunk);
  auto queue = [&] { return tasks.request_find({}, "abc", true, true, done) && start(tasks); };
  CHECK(queue());
  CHECK(tasks.request_find({}, "bc", true, true, done));
  CHECK(tasks.pump(false, {}).state == S::Cancelled && seen.empty());
  CHECK(start(tasks) && tasks.pump(false, {}).state == S::Published);
  CHECK(e.sel_start() == 1 && e.selected_text() == "bc" && seen == std::vector{F::Found});
  seen.clear();
  CHECK(queue());
  CHECK(!tasks.request_find({}, std::string(chunk + 1, 'a'), true, true, done));
  CHECK(tasks.pump(false, {}).state == S::Cancelled && seen.empty());
  CHECK(queue());
  tasks.cancel(TaskKind::Search);
  CHECK(tasks.pump(false, {}).state == S::Cancelled && seen.empty());
  CHECK(queue());
  e.move_doc_end(false);
  CHECK(tasks.pump(false, {}).state == S::Published && seen == std::vector{F::SelectionChanged});
  CHECK(!e.has_selection() && e.caret() == 7);
  seen.clear();
  CHECK(queue());
  CHECK(e.insert("!") == EditResult::Ok);
  CHECK(tasks.pump(false, {}).state == S::Stale && seen.empty() && e.caret() == 8);
}

TEST(literal_search_task_read_error_and_disk_replacement) {
  Editor e([] { return std::make_unique<PieceTree>(); });
  auto src = std::make_shared<Probe>();
  src->length = 32;
  CHECK(e.open(src));
  std::vector<F> seen;
  auto done = [&](F state) noexcept { seen.push_back(state); };
  DocumentTasks tasks(e, chunk);
  src->fail_on = src->reads + 1;
  CHECK(tasks.request_find({}, "y", true, true, done) && start(tasks));
  CHECK(tasks.pump(false, {}).state == S::Published && seen == std::vector{F::ReadFailed});
  seen.clear();
  platform::FileVersion disk{platform::FileState::Present, 1, 2, 32, 4};
  CHECK(tasks.request_find(disk, "y", true, true, done));
  CHECK(tasks.pump(false, disk).state == S::Started && finish(tasks));
  ++disk.file;
  CHECK(tasks.pump(false, disk).state == S::Stale && seen.empty());
  CHECK(!e.dirty() && !e.has_selection() && e.caret() == 0);
}
