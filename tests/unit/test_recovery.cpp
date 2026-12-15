#include "editor/recovery.hpp"

#include <algorithm>
#include <limits>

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
