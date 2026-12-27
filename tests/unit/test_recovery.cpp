#include "editor/recovery.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <new>
#include <thread>

#include "buffer/hash.hpp"
#include "buffer/piece_tree.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
Editor make_editor() { return Editor([] { return std::make_unique<PieceTree>(); }); }
std::string bytes(const ByteSource& source) {
  std::string result(source.size(), '?');
  CHECK(source.read_at(0, result));
  return result;
}
std::string text(const Editor& e) { return e.buffer().read(0, e.buffer().size()); }

struct MemoryStore {
  std::string log;
  size_t allowance = SIZE_MAX;
  bool fail_commit = false;
  unsigned calls = 0;
  size_t largest = 0;

  bool operator()(bool checkpoint, const RecoveryJournal::Emit& emit) {
    ++calls;
    std::string pending;
    auto& out = checkpoint ? pending : log;
    if (!emit([&](std::string_view part) {
          largest = std::max(largest, part.size());
          const size_t n = std::min(allowance, part.size());
          out.append(part.substr(0, n));
          allowance -= n;
          return n == part.size();
        })) return false;
    if (fail_commit) return false;
    if (checkpoint) log = std::move(pending);
    return true;
  }
};

const DraftOrigin named{"C:/资料/旧文🙂.md", {platform::FileState::Present, 9, 17, 31, 45}};

void check_log(const MemoryStore& store, const Editor& editor, const DraftOrigin& origin) {
  auto draft = recover_draft(memory_source(store.log));
  CHECK(draft);
  if (!draft) return;
  CHECK_EQ(draft->origin, origin);
  CHECK_EQ(draft->tail, DraftTail::Complete);
  CHECK_EQ(draft->valid_bytes, store.log.size());
  CHECK_EQ(draft->eol, editor.line_ending());
  CHECK_EQ(draft->bom, editor.content_start() == 3);
  CHECK_EQ(bytes(*draft->source), text(editor));
}
}  // namespace

TEST(recovery_checkpoint_and_incremental_edits_match_every_revision) {
  auto e = make_editor();
  CHECK(e.open(memory_source("\xef\xbb\xbf中文\r\nabc\n🙂")));
  RecoveryJournal journal(e);
  MemoryStore store;
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Checkpoint);
  if (store.log.empty()) return;
  check_log(store, e, named);
  e.move_doc_end(false);
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Unchanged);
  CHECK_EQ(store.calls, 1u);
  auto step = [&](size_t inserted) {
    const auto before = store.log.size();
    CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Delta);
    CHECK_EQ(store.log.size() - before, 48 + inserted);
    check_log(store, e, named);
  };
  CHECK_EQ(e.insert("z\n"), EditResult::Ok);
  step(3);
  CHECK(e.undo());
  step(0);
  CHECK(e.redo());
  step(3);
  e.move_doc_start(false);
  e.move_right(true);
  std::string copied;
  CHECK_EQ(e.cut(&copied), EditResult::Ok);
  step(0);
  CHECK(e.undo());
  step(copied.size());
  CHECK_EQ(e.insert("new"), EditResult::Ok);
  step(3);
  CHECK(!e.redo());
  CHECK_EQ(e.insert("missed"), EditResult::Ok);
  CHECK_EQ(e.newline(), EditResult::Ok);
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Checkpoint);
  check_log(store, e, named);
  e.new_document();
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
  check_log(store, e, {});
  CHECK_EQ(e.insert("未命名🙂"), EditResult::Ok);
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Delta);
  check_log(store, e, {});
}

TEST(recovery_follows_an_undo_of_several_edits_as_one) {
  auto e = make_editor();
  RecoveryJournal journal(e);
  MemoryStore store;
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Checkpoint);
  const auto follow = [&](bool done) {
    CHECK(done);
    CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Delta);
    check_log(store, e, named);
  };
  for (const char* c : {"字", "a", "🙂", "b"}) follow(e.type(c) == EditResult::Ok);
  follow(e.undo());
  CHECK_EQ(text(e), "");
  follow(e.redo());
  CHECK_EQ(text(e), "字a🙂b");
  for (int i = 0; i < 3; ++i) follow(e.backspace() == EditResult::Ok);
  follow(e.undo());
  CHECK_EQ(text(e), "字a🙂b");
  follow(e.redo());
  CHECK_EQ(text(e), "字");
}

TEST(recovery_every_partial_record_and_bit_flip_stops_at_last_good_prefix) {
  auto e = make_editor();
  RecoveryJournal journal(e);
  MemoryStore store;
  CHECK_EQ(e.insert("base"), EditResult::Ok);
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Checkpoint);
  if (store.log.empty()) return;
  const auto a = store.log.size();
  CHECK_EQ(e.insert("中"), EditResult::Ok);
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Delta);
  const auto b = store.log.size();
  CHECK_EQ(e.insert("🙂"), EditResult::Ok);
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Delta);
  for (size_t i = 0; i < store.log.size(); ++i) {
    for (bool flip : {false, true}) {
      auto log = store.log;
      if (flip) log[i] ^= 1;
      else log.resize(i);
      auto r = recover_draft(memory_source(std::move(log)));
      if (i < a) {
        CHECK(!r && r.error() == DraftError::Invalid);
        continue;
      }
      CHECK(r);
      if (!r) continue;
      CHECK_EQ(r->valid_bytes, i < b ? a : b);
      CHECK_EQ(bytes(*r->source), i < b ? "base" : "base中");
      if (!flip && (i == a || i == b)) CHECK_EQ(r->tail, DraftTail::Complete);
      else if (!flip) CHECK_EQ(r->tail, DraftTail::Truncated);
      else CHECK(r->tail != DraftTail::Complete);
    }
  }
}

TEST(recovery_failed_append_and_replacement_force_safe_retry) {
  auto e = make_editor();
  RecoveryJournal journal(e);
  MemoryStore store;
  CHECK_EQ(e.insert("first"), EditResult::Ok);
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
  const auto good = store.log;
  CHECK_EQ(e.insert("second"), EditResult::Ok);
  store.allowance = 41;
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Failed);
  CHECK(store.log.size() > good.size());
  auto partial = recover_draft(memory_source(store.log));
  CHECK(partial && partial->tail == DraftTail::Truncated && bytes(*partial->source) == "first");
  const auto damaged = store.log;
  store.allowance = 3;
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Failed);
  CHECK_EQ(store.log, damaged);
  store.allowance = SIZE_MAX;
  store.fail_commit = true;
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Failed);
  CHECK_EQ(store.log, damaged);
  store.fail_commit = false;
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
  check_log(store, e, {});
  CHECK_EQ(e.insert("again"), EditResult::Ok);
  store.fail_commit = true;
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Failed);
  store.fail_commit = false;
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
  check_log(store, e, {});
  CHECK(e.dirty() && e.undo());
  CHECK_EQ(text(e), "firstsecond");
}

TEST(recovery_limits_and_failed_reads) {
  struct Fallible final : ByteSource {
    std::string data = std::string(200000, 'x');
    bool fail = false;
    uint64_t size() const override { return data.size(); }
    bool read_at(uint64_t at, std::span<char> out) const override {
      if (fail && at >= 65536) return false;
      if (at > size() || out.size() > size() - at) return false;
      std::copy_n(data.data() + at, out.size(), out.data());
      return true;
    }
  };
  auto e = make_editor();
  auto src = std::make_shared<Fallible>();
  CHECK(e.open(src));
  RecoveryJournal journal(e);
  MemoryStore store;
  src->fail = true;
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Failed);
  CHECK(store.log.empty());
  src->fail = false;
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Checkpoint);
  CHECK(store.largest <= 65536);
  auto damaged = std::make_shared<Fallible>();
  damaged->data = store.log;
  damaged->fail = true;
  auto read = recover_draft(damaged);
  CHECK(!read && read.error() == DraftError::ReadFailed);
  CHECK_EQ(e.insert(std::string((16u << 20) + 1, 'y')), EditResult::Ok);
  CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Checkpoint);
  CHECK(store.largest <= 65536);
  CHECK_EQ(store.log.size(), e.buffer().size() + named.path.size() + 80);
}

TEST(recovery_rejects_impossible_records_even_with_matching_hash) {
  auto e = make_editor();
  CHECK(e.open(memory_source("\xef\xbb\xbf中")));
  RecoveryJournal journal(e);
  MemoryStore store;
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
  if (store.log.empty()) return;
  const auto start = store.log.size();
  const auto seed = fnv1a64(std::string_view(store.log).substr(0, start - 8));
  CHECK_EQ(e.insert("x"), EditResult::Ok);
  CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Delta);
  if (store.log.size() != start + 49) return;
  auto reject = [&](size_t field, unsigned char value) {
    auto s = store.log;
    s[start + field] = static_cast<char>(value);
    uint64_t sum = fnv1a64(std::string_view(s).substr(start, 41), seed);
    for (unsigned i = 0; i < 8; ++i) s[start + 41 + i] = static_cast<char>(sum >> (8 * i));
    auto r = recover_draft(memory_source(std::move(s)));
    CHECK(r && r->tail == DraftTail::Damaged && r->valid_bytes == start);
    if (r) CHECK_EQ(bytes(*r->source), "\xef\xbb\xbf中");
  };
  reject(8, 0);      // stale revision
  reject(16, 0);     // before the signature
  reject(16, 4);     // splits a multibyte character
  reject(23, 255);   // huge start
  reject(24, 1);     // deletion splits a character
  reject(31, 255);   // huge removal
  reject(40, 0);     // embedded NUL
  reject(40, 255);   // invalid UTF-8
  auto impossible = store.log;
  std::fill_n(impossible.begin() + 64, 8, '\xff');
  CHECK(!recover_draft(memory_source(impossible)));
  CHECK(!recover_draft(nullptr));
}

TEST(recovery_edit_during_write_never_certifies_mixed_revisions) {
  for (bool checkpoint : {false, true}) {
    for (bool after_emit : {false, true}) {
      auto e = make_editor();
      RecoveryJournal journal(e);
      MemoryStore store;
      CHECK_EQ(e.insert("A"), EditResult::Ok);
      CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
      e.move_doc_start(false);
      CHECK_EQ(e.insert("X"), EditResult::Ok);
      if (checkpoint) journal.reset();
      const auto mutate = [&] {
        e.move_doc_start(false);
        CHECK_EQ(e.insert("Y"), EditResult::Ok);
      };
      const auto result = journal.sync({}, [&](bool full, const RecoveryJournal::Emit& emit) {
        CHECK_EQ(full, checkpoint);
        bool first = true;
        bool committed = store(full, [&](const RecoveryJournal::Write& write) {
          return emit([&](std::string_view part) {
            if (!write(part)) return false;
            if (first && !after_emit) mutate();
            first = false;
            return true;
          });
        });
        if (after_emit) mutate();
        return committed;
      });
      CHECK_EQ(result, JournalResult::Failed);
      auto r = recover_draft(memory_source(store.log));
      CHECK(r);
      if (r) CHECK_EQ(bytes(*r->source), after_emit ? "XA" : "A");
      CHECK_EQ(text(e), "YXA");
      CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
      check_log(store, e, {});
    }
  }
}

namespace {
// Holds the thread at its first block, or before that block number `hold_at`, until it is let go.
struct SlowStore {
  MemoryStore store;
  std::atomic<bool> held{false}, go{false};
  unsigned blocks = 0, hold_at = 0;
  bool fail_append = false;
  bool operator()(bool checkpoint, const RecoveryJournal::Emit& emit) {
    if (!checkpoint) return !fail_append && store(false, emit);
    return store(true, [&](const RecoveryJournal::Write& write) {
      return emit([&](std::string_view part) {
        if (blocks++ == hold_at) {
          held = true;
          while (!go) std::this_thread::yield();
        }
        return write(part);
      });
    });
  }
  void wait() { while (!held) std::this_thread::yield(); }
};
JournalResult collect(RecoveryJournal& journal) {
  for (;;) {
    const auto r = journal.poll();
    if (r != JournalResult::Pending) return r;
    std::this_thread::yield();
  }
}
constexpr uint64_t kBudget = 64u << 20;
}  // namespace

TEST(recovery_checkpoint_behind_takes_the_edits_made_meanwhile) {
  auto e = make_editor();
  std::string big;
  for (int i = 0; i < 40000; ++i) big += "一行正文🙂\r\n";
  CHECK(e.open(memory_source("\xef\xbb\xbf" + big)));
  e.move_doc_end(false);
  CHECK_EQ(e.insert("首"), EditResult::Ok);
  RecoveryJournal journal(e);
  SlowStore slow;
  slow.hold_at = 3;
  CHECK_EQ(journal.sync_behind(named, std::ref(slow), kBudget), JournalResult::Pending);
  slow.wait();
  CHECK(journal.pending() && journal.poll() == JournalResult::Pending);
  // Others may still read the document.
  CHECK(e.snapshot(kBudget, std::nullopt));
  const auto step = [&] { CHECK_EQ(journal.sync_behind(named, std::ref(slow), kBudget), JournalResult::Pending); };
  e.move_doc_start(false); CHECK_EQ(e.insert("甲\r\n乙"), EditResult::Ok); step();
  CHECK(e.undo()); step();
  CHECK(e.redo()); step();
  step();  // nothing new
  CHECK_EQ(e.backspace(), EditResult::Ok); step();
  e.move_doc_end(false); CHECK_EQ(e.insert(std::string(200000, 'z')), EditResult::Ok); step();
  slow.go = true;
  CHECK_EQ(collect(journal), JournalResult::Checkpoint);
  CHECK(!journal.pending() && journal.poll() == JournalResult::Unchanged);
  CHECK(slow.store.largest <= 65536);
  check_log(slow.store, e, named);
  CHECK_EQ(slow.store.calls, 2u);  // and from now on small records again, at once
  CHECK_EQ(e.insert("尾"), EditResult::Ok);
  CHECK_EQ(journal.sync_behind(named, std::ref(slow), kBudget), JournalResult::Delta);
  check_log(slow.store, e, named);
}

// Who types without a pause leaves no time for poll().
TEST(recovery_checkpoint_behind_is_collected_by_the_next_edit) {
  for (const bool fails : {false, true}) {
    auto e = make_editor();
    CHECK_EQ(e.insert("A"), EditResult::Ok);
    RecoveryJournal journal(e);
    SlowStore slow;
    slow.go = true;
    slow.store.fail_commit = fails;
    std::atomic<int> told{0};
    auto result = journal.sync_behind({}, std::ref(slow), kBudget, [&] { ++told; });
    CHECK_EQ(result, JournalResult::Pending);
    for (int i = 0; i < 5000 && result == JournalResult::Pending; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      CHECK_EQ(e.insert("b"), EditResult::Ok);
      result = journal.sync_behind({}, std::ref(slow), kBudget);
    }
    CHECK_EQ(result, fails ? JournalResult::Failed : JournalResult::Checkpoint);
    CHECK(!journal.pending() && told == 1);
    if (!fails) check_log(slow.store, e, {});
    journal.reset();  // whoever is told finds something to collect
    told = 0;
    CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget, [&] { ++told; }), JournalResult::Pending);
    while (!told) std::this_thread::yield();
    CHECK_EQ(journal.poll(), fails ? JournalResult::Failed : JournalResult::Checkpoint);
  }
}

TEST(recovery_checkpoint_behind_starts_again_when_it_cannot_go_on) {
  for (int why = 0; why < 3; ++why) {
    auto e = make_editor();
    CHECK_EQ(e.insert("A"), EditResult::Ok);
    RecoveryJournal journal(e);
    SlowStore slow;
    CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
    slow.wait();
    DraftOrigin origin;
    CHECK_EQ(e.insert("B"), EditResult::Ok);
    if (why == 0) CHECK_EQ(e.insert("C"), EditResult::Ok);  // one that the journal was not told of
    if (why == 1) origin = named;
    if (why == 2) CHECK_EQ(e.insert(std::string((16u << 20) + 1, 'x')), EditResult::Ok);
    CHECK_EQ(journal.sync_behind(origin, std::ref(slow), kBudget), JournalResult::Pending);
    CHECK_EQ(e.insert("D"), EditResult::Ok);
    CHECK_EQ(journal.sync_behind(origin, std::ref(slow), kBudget), JournalResult::Pending);
    slow.go = true;
    CHECK_EQ(collect(journal), JournalResult::Checkpoint);
    check_log(slow.store, e, origin);
  }
}

// What a log may hold is counted on from the edits that waited: a longer one could not be read again.
TEST(recovery_checkpoint_behind_keeps_the_limits_of_a_log) {
  for (const int edits : {65535, 65536, 65537}) {
    auto e = make_editor();
    CHECK_EQ(e.insert("A"), EditResult::Ok);
    RecoveryJournal journal(e);
    SlowStore slow;
    CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
    slow.wait();
    for (int i = 0; i < edits; ++i) {
      CHECK_EQ(i % 2 ? e.backspace() : e.insert("b"), EditResult::Ok);
      if (journal.sync_behind({}, std::ref(slow), kBudget) != JournalResult::Pending) CHECK(false);
    }
    slow.go = true;
    CHECK_EQ(collect(journal), JournalResult::Checkpoint);
    check_log(slow.store, e, {});
    for (const char* last : {"y", "z"}) {
      CHECK_EQ(e.insert(last), EditResult::Ok);
      if (journal.sync_behind({}, std::ref(slow), kBudget) == JournalResult::Pending) CHECK_EQ(collect(journal), JournalResult::Checkpoint);
      check_log(slow.store, e, {});
    }
  }
  for (const uint64_t more : {uint64_t{0}, uint64_t{1}}) {
    auto e = make_editor();
    CHECK_EQ(e.insert("A"), EditResult::Ok);
    RecoveryJournal journal(e);
    SlowStore slow;
    CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
    slow.wait();
    CHECK_EQ(e.insert(std::string((16u << 20) - 1 + more, 'x')), EditResult::Ok);
    CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
    slow.go = true;
    CHECK_EQ(collect(journal), JournalResult::Checkpoint);
    for (const char* last : {"y", "z"}) {
      CHECK_EQ(e.insert(last), EditResult::Ok);
      if (journal.sync_behind({}, std::ref(slow), kBudget) == JournalResult::Pending) CHECK_EQ(collect(journal), JournalResult::Checkpoint);
      check_log(slow.store, e, {});
    }
  }
}

TEST(recovery_checkpoint_behind_checks_the_origin_again) {
  auto e = make_editor();
  CHECK_EQ(e.insert("A"), EditResult::Ok);
  RecoveryJournal journal(e);
  const DraftOrigin invalid{"C:/a.md", {}};
  for (const bool back : {false, true}) {
    SlowStore slow;
    journal.reset();
    CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
    slow.wait();
    CHECK_EQ(journal.sync_behind(back ? named : invalid, std::ref(slow), kBudget), JournalResult::Pending);
    if (back) CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
    slow.go = true;
    CHECK_EQ(collect(journal), back ? JournalResult::Checkpoint : JournalResult::Failed);
    if (back) check_log(slow.store, e, {});
    journal.reset();
  }
}

TEST(recovery_checkpoint_behind_fails_and_stops_without_harm) {
  auto e = make_editor();
  CHECK_EQ(e.insert("old"), EditResult::Ok);
  RecoveryJournal journal(e);
  SlowStore slow;
  slow.go = true;
  CHECK_EQ(journal.sync({}, std::ref(slow)), JournalResult::Checkpoint);
  const auto kept = slow.store.log;
  const auto begin = [&] {
    CHECK_EQ(e.insert("n"), EditResult::Ok);
    journal.reset();
    CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
  };
  slow.store.fail_commit = true;
  begin();
  CHECK_EQ(collect(journal), JournalResult::Failed);
  CHECK_EQ(slow.store.log, kept);
  slow.store.fail_commit = false;
  slow.held = slow.go = false;  // stopped in the middle
  slow.blocks = 0;
  begin();
  slow.wait();
  std::thread later([&] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); slow.go = true; });
  journal.reset();
  CHECK(slow.go && !journal.pending());
  later.join();
  CHECK_EQ(slow.store.log, kept);
  slow.held = slow.go = false;  // the edits made meanwhile cannot be added
  slow.blocks = 0;
  begin();
  slow.wait();
  CHECK_EQ(e.insert("m"), EditResult::Ok);
  CHECK_EQ(journal.sync_behind({}, std::ref(slow), kBudget), JournalResult::Pending);
  slow.fail_append = slow.go = true;
  CHECK_EQ(collect(journal), JournalResult::Failed);
  slow.fail_append = false;
  CHECK_EQ(journal.sync_behind({}, std::ref(slow), 0), JournalResult::Checkpoint);  // no snapshot: at once
  check_log(slow.store, e, {});
}

TEST(recovery_restore_keeps_byte_semantics_and_starts_dirty) {
  const std::string signature = "\xef\xbb\xbf";
  for (bool bom : {false, true}) {
    for (std::string body : {"", "普通🙂", "混合\n行\r\n", "\xef\xbb\xbf正文"}) {
      auto old = make_editor();
      CHECK(old.open(memory_source((bom ? signature : "") + body)));
      CHECK_EQ(old.insert("old"), EditResult::Ok);
      CHECK_EQ(old.insert("future"), EditResult::Ok);
      CHECK(old.undo());
      auto view = old.snapshot(1 << 20, {});
      CHECK(view);
      const auto rev = old.revision();
      RecoveryJournal journal(old);
      MemoryStore store;
      CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
      const auto expected = (bom ? signature : "") + body;
      RecoveredDraft draft{named, memory_source(expected), LineEnding::CrLf, bom, 1000, 80, DraftTail::Complete};
      CHECK(old.restore(draft));
      CHECK_EQ(text(old), expected);
      CHECK_EQ(old.revision(), rev + 1);
      CHECK(!old.last_edit());
      CHECK(old.dirty() && !old.undo() && !old.redo());
      if (view) CHECK(!old.is_current(*view, {}));
      CHECK_EQ(old.content_start(), bom ? 3u : 0u);
      CHECK_EQ(old.caret(), old.content_start());
      CHECK_EQ(old.backspace(), EditResult::NoChange);
      old.select_all();
      CHECK_EQ(old.selected_text(), body);
      CHECK_EQ(journal.sync({}, std::ref(store)), JournalResult::Checkpoint);
      check_log(store, old, {});
      old.move_doc_end(false);
      CHECK_EQ(old.newline(), EditResult::Ok);
      CHECK_EQ(text(old), expected + "\r\n");
      CHECK(old.undo() && old.dirty());
      CHECK_EQ(text(old), expected);
      old.mark_saved();
      CHECK(!old.dirty());
      CHECK(old.redo() && old.dirty());
      CHECK(old.undo() && !old.dirty());
    }
  }
}

TEST(recovery_restore_prefix_round_trip_after_source_release) {
  for (auto tail : {DraftTail::Complete, DraftTail::Truncated, DraftTail::Damaged}) {
    auto original = make_editor();
    CHECK(original.open(memory_source("a\r\n")));
    original.select_all();
    CHECK_EQ(original.insert("\xef\xbb\xbf字"), EditResult::Ok);
    MemoryStore store;
    RecoveryJournal journal(original);
    CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Checkpoint);
    CHECK_EQ(original.insert("尾"), EditResult::Ok);
    CHECK_EQ(journal.sync(named, std::ref(store)), JournalResult::Delta);
    if (tail == DraftTail::Truncated) store.log.pop_back();
    if (tail == DraftTail::Damaged) store.log.back() ^= 1;
    auto r = recover_draft(memory_source(std::move(store.log)));
    CHECK(r && r->tail == tail);
    if (!r) continue;
    auto e = make_editor();
    CHECK(e.restore(*r));
    r = std::unexpected(DraftError::Invalid);
    CHECK_EQ(e.content_start(), 0u);
    CHECK_EQ(text(e), tail == DraftTail::Complete ? "\xef\xbb\xbf字尾" : "\xef\xbb\xbf字");
    CHECK_EQ(e.delete_forward(), EditResult::Ok);
    CHECK_EQ(text(e), tail == DraftTail::Complete ? "字尾" : "字");
    CHECK_EQ(e.line_ending(), LineEnding::CrLf);
    CHECK(e.undo() && e.dirty());
    RecoveryJournal next(e);
    CHECK_EQ(next.sync(named, std::ref(store)), JournalResult::Checkpoint);
    check_log(store, e, named);
  }
}

TEST(recovery_restore_rejects_invalid_candidates_without_changing_session) {
  struct FailsOnLoad final : ByteSource {
    mutable unsigned reads = 0;
    uint64_t size() const override { return 3; }
    bool read_at(uint64_t at, std::span<char> out) const override {
      if (++reads > 1 || at != 0 || out.size() != 3) return false;
      std::fill(out.begin(), out.end(), 'a');
      return true;
    }
  };
  auto e = make_editor();
  CHECK(e.open(memory_source("\xef\xbb\xbf保存\r\n")));
  CHECK_EQ(e.insert("x"), EditResult::Ok);
  CHECK_EQ(e.insert("y"), EditResult::Ok);
  CHECK(e.undo());
  e.select_all();
  auto snapshot = e.snapshot(1 << 20, {});
  CHECK(snapshot);
  const auto rev = e.revision();
  auto reject = [&](std::shared_ptr<const ByteSource> source, bool bom, LineEnding eol = LineEnding::Lf) {
    CHECK(!e.restore({{}, source, eol, bom, 1, 80, DraftTail::Complete}));
    CHECK_EQ(e.revision(), rev);
    CHECK(e.dirty() && e.last_edit() && e.last_edit()->removed == 1);
    CHECK_EQ(e.selected_text(), "x保存\r\n");
    CHECK_EQ(e.line_ending(), LineEnding::CrLf);
    CHECK_EQ(e.content_start(), 3u);
    if (snapshot) CHECK(e.is_current(*snapshot, {}));
  };
  reject(nullptr, false);
  reject(memory_source("a\xff"), false);
  reject(memory_source(std::string("a\0", 2)), false);
  reject(memory_source("abc"), true);
  reject(memory_source("abc"), false, static_cast<LineEnding>(5));
  auto faulty = std::make_shared<FailsOnLoad>();
  reject(faulty, false);
  CHECK_EQ(faulty->reads, 2u);
  CHECK(e.redo());
  CHECK_EQ(text(e), "\xef\xbb\xbfxy保存\r\n");
  CHECK(e.undo() && e.undo() && !e.dirty());
}

TEST(recovery_restore_reports_allocation_failure_and_can_retry) {
  bool fail = false;
  Editor e([&] {
    if (fail) throw std::bad_alloc();
    return std::make_unique<PieceTree>();
  });
  CHECK_EQ(e.insert("prior"), EditResult::Ok);
  e.select_all();
  auto view = e.snapshot(1 << 20, {});
  RecoveredDraft draft{{}, memory_source("draft"), LineEnding::Lf, false, 1, 85, DraftTail::Complete};
  fail = true;
  try {
    CHECK(!e.restore(draft));
  } catch (const std::bad_alloc&) {
    CHECK(false);
  }
  fail = false;
  CHECK(view && e.is_current(*view, {}));
  CHECK_EQ(e.selected_text(), "prior");
  CHECK(e.dirty() && e.undo() && !e.dirty());
  CHECK(e.restore(draft));
  CHECK_EQ(text(e), "draft");
  CHECK(e.dirty());
}
