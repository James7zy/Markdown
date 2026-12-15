#include "editor/document_tasks.hpp"

#include <chrono>
#include <random>

#include "buffer/piece_tree.hpp"
#include "editor/recovery.hpp"
#include "test.hpp"

using namespace markdow;
namespace {
using S = TaskState;
using R = ReplaceState;
constexpr uint64_t block = 65536;
const std::string bom = "\xef\xbb\xbf";

struct Case {
  Editor editor{[] { return std::make_unique<PieceTree>(); }};
  DocumentTasks tasks{editor, 72ull << 20};
  std::optional<ReplaceResult> report;
  DocumentTasks::Disk disk;

  explicit Case(std::string text = "") { CHECK(editor.open(memory_source(std::move(text)))); }
  auto done() { return [this](ReplaceResult r) noexcept { report = r; }; }
  bool queue(std::string_view word, std::string_view to, bool all = true, bool sensitive = true,
             uint64_t budget = 32ull << 20) {
    report.reset();
    return tasks.request_replace(disk, word, to, sensitive, all, done(), budget);
  }
  bool ready() {
    if (tasks.pump(false, disk).state != S::Started) return false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!tasks.ready()) {
      if (std::chrono::steady_clock::now() > deadline) return false;
      std::this_thread::yield();
    }
    return true;
  }
  bool publish(R state, uint64_t count = 0) {
    return tasks.pump(false, disk).state == S::Published && report && report->state == state && report->count == count;
  }
  std::string text() const { return editor.buffer().read(0, editor.buffer().size()); }
};

struct Probe final : ByteSource {
  mutable size_t reads = 0;
  size_t fail_on = 0;
  uint64_t size() const override { return 4 * block; }
  bool read_at(uint64_t at, std::span<char> out) const override {
    if (out.size() > block || ++reads == fail_on) return false;
    std::fill(out.begin(), out.end(), 'x');
    if (at == 0 && !out.empty()) out[0] = 'y';
    return true;
  }
};
}  // namespace

TEST(literal_replace_single_reverse_selection_wrap_and_history) {
  Case c("猫🙂 ABC aBc");
  auto& e = c.editor;
  e.move_doc_end(false);
  e.set_caret(e.caret() - 3, true);
  const auto rev = e.revision();
  CHECK(c.queue(std::string("abc"), std::string("字"), false, false) && c.ready() && c.publish(R::Replaced, 1));
  CHECK(c.text() == "猫🙂 ABC 字" && e.caret() == c.text().size() && e.dirty() && e.revision() == rev + 1);
  CHECK(c.queue("ABC", "", false) && c.ready() && c.publish(R::Replaced, 1));
  CHECK(c.text() == "猫🙂  字" && e.caret() == 8);
  CHECK(e.undo() && c.text() == "猫🙂 ABC 字" && e.undo() && !e.dirty() && c.text() == "猫🙂 ABC aBc");
  CHECK(e.redo() && e.redo() && c.text() == "猫🙂  字");
}

TEST(literal_replace_all_nonoverlap_bom_breaks_and_recovery) {
  const auto original = bom + "aaa\r\nAAa\n" + bom + "aa";
  Case c(original);
  auto& e = c.editor;
  RecoveryJournal journal(e);
  std::string log;
  auto sync = [&](JournalResult want) {
    CHECK(journal.sync({}, [&](bool full, const RecoveryJournal::Emit& emit) {
      if (full) log.clear();
      return emit([&](std::string_view bytes) { log += bytes; return true; });
    }) == want);
    auto draft = recover_draft(memory_source(log));
    CHECK(draft && draft->tail == DraftTail::Complete);
    if (!draft) return;
    std::string got(draft->source->size(), ' ');
    CHECK(draft->source->read_at(0, got) && got == c.text());
  };
  sync(JournalResult::Checkpoint);
  const auto rev = e.revision();
  CHECK(c.queue("aa", "aaa\n", true, false) && c.ready() && c.publish(R::Replaced, 3));
  const auto expected = bom + "aaa\r\na\r\naaa\r\na\n" + bom + "aaa\r\n";
  CHECK(c.text() == expected && e.buffer().line_count() == 6 && e.revision() == rev + 1);
  sync(JournalResult::Delta);
  CHECK(e.undo() && !e.dirty() && c.text() == original);
  sync(JournalResult::Delta);
  CHECK(e.redo() && e.dirty() && c.text() == expected);
  sync(JournalResult::Delta);
  CHECK(c.queue(bom, "中") && c.ready() && c.publish(R::Replaced, 1));
  CHECK(c.text() == bom + "aaa\r\na\r\naaa\r\na\n中aaa\r\n");
}

TEST(literal_replace_cross_chunk_and_new_crlf) {
  const std::string pad(block - 1, 'x');
  Case c(pad + "🙂猫\r\n" + pad + "🙂猫");
  CHECK(c.queue("🙂猫", "Y") && c.ready() && c.publish(R::Replaced, 2));
  CHECK(c.text() == pad + "Y\r\n" + pad + "Y");
  CHECK(c.queue("\n", "z") && c.ready() && c.publish(R::NotFound));
  CHECK(c.queue("\r", "z") && c.ready() && c.publish(R::NotFound));
  CHECK(c.queue("\r\n", "") && c.ready() && c.publish(R::Replaced, 1));
  CHECK(c.text() == pad + "Y" + pad + "Y");
  Case edge("a\rX\nb");
  CHECK(edge.queue("X", "") && edge.ready() && edge.publish(R::Replaced, 1));
  CHECK(edge.editor.caret() == 1 && edge.text() == "a\r\nb");
  CHECK(edge.editor.undo() && edge.text() == "a\rX\nb");
  CHECK(edge.editor.redo() && edge.editor.caret() == 1);
}

TEST(literal_replace_budget_noop_invalid_and_history) {
  Case c("aaaa");
  auto& e = c.editor;
  CHECK(e.insert("X") == EditResult::Ok && e.undo());
  e.select_all();
  const auto rev = e.revision();
  CHECK(c.queue("a", "a") && c.ready() && c.publish(R::Unchanged, 4));
  CHECK(c.queue("a", "zz", true, true, 1) && c.ready() && c.publish(R::BudgetExceeded));
  CHECK(c.queue("b", "") && c.ready() && c.publish(R::NotFound));
  for (auto s : {std::string("\0", 1), std::string("\xc0"), std::string(65537, 'a')}) {
    CHECK(!c.queue(s, "a") && !c.queue("a", s));
  }
  CHECK(!c.queue("", "a"));
  CHECK(e.selected_text() == "aaaa" && !e.dirty() && rev == e.revision() && e.redo() && c.text() == "Xaaaa");
  CHECK(e.undo() && c.queue("a", "") && c.ready() && c.publish(R::Replaced, 4));
  CHECK(c.text().empty() && !e.redo() && e.undo() && c.text() == "aaaa");
  Case dense(std::string((1u << 20) + 1, 'x'));
  CHECK(dense.queue("x", "") && dense.ready() && dense.publish(R::BudgetExceeded));
  CHECK(!dense.editor.dirty() && !dense.editor.undo());
  Case expansion(std::string(1025, 'x'));
  CHECK(expansion.queue("x", std::string(block, 'y')) && expansion.ready() && expansion.publish(R::BudgetExceeded));
  CHECK(!expansion.editor.dirty() && expansion.text() == std::string(1025, 'x'));
}

TEST(literal_replace_cancel_supersede_move_and_stale) {
  Case c("cat cat");
  auto& e = c.editor;
  auto begin = [&] { return c.queue("cat", "dog") && c.ready(); };
  CHECK(begin());
  CHECK(c.tasks.pump(true, {}).state == S::Deferred && !c.report && c.text() == "cat cat");
  c.tasks.cancel(TaskKind::Search);
  CHECK(c.tasks.pump(false, {}).state == S::Cancelled && !c.report);
  CHECK(begin() && !c.tasks.request_find({}, "", true, true, [](FindState) noexcept {}));
  CHECK(c.tasks.pump(false, {}).state == S::Cancelled && !c.report);
  CHECK(begin());
  e.move_doc_end(false);
  CHECK(c.publish(R::SelectionChanged) && e.caret() == 7);
  CHECK(begin() && e.insert("!") == EditResult::Ok && e.undo());
  CHECK(c.tasks.pump(false, {}).state == S::Stale && !c.report);
  c.disk = platform::FileVersion{platform::FileState::Present, 1, 1, 7, 0};
  CHECK(begin());
  ++c.disk->file;
  CHECK(c.tasks.pump(false, c.disk).state == S::Stale && !c.report);
  CHECK(!e.dirty() && c.text() == "cat cat" && e.redo() && c.text() == "cat cat!");
}

TEST(literal_replace_read_error_after_hit_and_nearby_single) {
  Case c;
  auto src = std::make_shared<Probe>();
  CHECK(c.editor.open(src));
  src->reads = 0;
  src->fail_on = 3;
  CHECK(c.queue("y", "z") && c.ready() && c.publish(R::ReadFailed));
  CHECK(!c.editor.dirty() && !c.editor.undo() && src->reads == 3);
  src->reads = 0;
  src->fail_on = 0;
  CHECK(c.queue("y", "z", false) && c.ready());
  auto reads = src->reads;
  CHECK(c.publish(R::Replaced, 1) && src->reads == reads && reads <= 2);
  CHECK(c.editor.buffer().read(0, 2) == "zx");
}

TEST(literal_replace_seeded_reference_with_prior_edits) {
  Case c;
  std::mt19937 rng(5517);
  auto& e = c.editor;
  for (int i = 0; i < 240; ++i) {
    std::string original;
    for (int j = 0; j < 60; ++j) original += std::array{"ab", "a", "猫", "b", "\n", "🙂"}[rng() % 6];
    CHECK(e.open(memory_source(original)));
    e.set_caret(rng() % (original.size() + 1), false);
    CHECK(e.insert("delete") == EditResult::Ok);
    for (int j = 0; j < 6; ++j) CHECK(e.backspace() == EditResult::Ok);
    CHECK(e.insert("ab猫a") == EditResult::Ok);
    const auto before = c.text();
    const std::string from = std::array{"a", "ab", "猫", "a猫", "🙂", "\n"}[rng() % 6];
    const std::string to = std::array{"b", "aa", "z\n", "", "ab猫🙂"}[rng() % 5];
    std::string want = before;
    size_t count = 0;
    for (auto at = want.find(from); at != std::string::npos; at = want.find(from, at + to.size())) {
      want.replace(at, from.size(), to);
      ++count;
    }
    CHECK(c.queue(from, to) && c.ready() && c.publish(count ? R::Replaced : R::NotFound, count));
    CHECK(c.text() == want);
    if (!count || c.text() != want) continue;
    uint64_t line = 0;
    for (size_t j = 0; j < want.size(); ++j)
      if (want[j] == '\n') CHECK(e.buffer().line_start(++line) == j + 1);
    CHECK(e.buffer().line_count() == line + 1);
    CHECK(e.insert("!") == EditResult::Ok && e.undo() && e.undo() && c.text() == before);
    CHECK(e.redo() && c.text() == want && e.undo() && e.undo() && c.text() == original);
  }
}

TEST(literal_replace_patch_belongs_to_one_tree_and_version) {
  PieceTree a(1), b(1);
  CHECK(a.load(memory_source("a\rXY\n中")) && b.load(memory_source("a\rXY\n中")));
  auto view = a.snapshot(4096);
  if (!view) { CHECK(false); return; }
  const auto prepare = [&](uint64_t at, uint64_t n) {
    return PieceTree::prepare_patch(*view->source, std::array{at}, n, "", {}, 4096);
  };
  CHECK(!prepare(6, 1) && !prepare(5, 1));
  auto patch = prepare(2, 2);
  auto other = prepare(2, 1);
  CHECK(patch && other);
  if (!patch || !other) return;
  CHECK(!b.commit(std::move(*patch)) && b.read(0, b.size()) == "a\rXY\n中");
  CHECK(patch->caret() == 1 && a.commit(std::move(*patch)));
  CHECK(!a.commit(std::move(*patch)) && a.read(0, a.size()) == "a\r\n中");
  CHECK(a.undo() == EditStatus::Ok && !a.commit(std::move(*other)));
  CHECK(a.redo() == EditStatus::Ok && a.read(0, a.size()) == "a\r\n中");
}

TEST(literal_replace_cancel_during_read_and_reject_late_patch_failure) {
  struct Paused final : ByteSource {
    mutable std::atomic_bool pause{}, inside{};
    mutable size_t reads = 0;
    size_t fail_on = 0;
    uint64_t size() const override { return block + 3; }
    bool read_at(uint64_t at, std::span<char> out) const override {
      if (pause) {
        inside = true;
        pause.wait(true);
      }
      if (++reads == fail_on) return false;
      std::fill(out.begin(), out.end(), 'x');
      if (at == 0 && !out.empty()) out.front() = 'a';
      if (at + out.size() == size() && !out.empty()) out.back() = 'a';
      return true;
    }
  };
  Case c;
  auto src = std::make_shared<Paused>();
  CHECK(c.editor.open(src));
  src->pause = true;
  CHECK(c.queue("a", "z") && c.tasks.pump(false, {}).state == S::Started);
  auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!src->inside && std::chrono::steady_clock::now() < until) std::this_thread::yield();
  CHECK(src->inside);
  c.tasks.cancel(TaskKind::Search);
  src->pause = false;
  src->pause.notify_all();
  while (!c.tasks.ready() && std::chrono::steady_clock::now() < until) std::this_thread::yield();
  if (!c.tasks.ready()) { CHECK(false); return; }
  CHECK(c.tasks.pump(false, {}).state == S::Cancelled && !c.report);
  src->reads = 0;
  src->fail_on = 4;  // Finish scanning, fail in the second block of the prepared tree.
  CHECK(c.queue("a", "z") && c.ready() && c.publish(R::ReadFailed));
  CHECK(!c.editor.dirty() && !c.editor.undo() && c.text() == "a" + std::string(block + 1, 'x') + "a");
  CHECK(c.queue("a", "z") && c.ready() && c.publish(R::Replaced, 2));
  CHECK(c.text() == "z" + std::string(block + 1, 'x') + "z");
}
