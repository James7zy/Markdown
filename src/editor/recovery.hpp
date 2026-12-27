#pragma once
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "editor/editor.hpp"

namespace markdow {

struct DraftOrigin {
  std::string path;
  platform::FileVersion disk;
  bool operator==(const DraftOrigin&) const = default;
};

enum class DraftTail { Complete, Truncated, Damaged };
enum class DraftError { Invalid, ReadFailed, ResourceLimit };

struct RecoveredDraft {
  DraftOrigin origin;
  std::shared_ptr<const ByteSource> source;
  LineEnding eol;
  bool bom;
  uint64_t revision;
  uint64_t valid_bytes;
  DraftTail tail;
};

// The log must stay immutable for the lifetime of the recovered view.
std::expected<RecoveredDraft, DraftError> recover_draft(std::shared_ptr<const ByteSource> log);

enum class JournalResult { Unchanged, Checkpoint, Delta, Pending, Failed };

class RecoveryJournal {
 public:
  // The store calls emit synchronously once, then acknowledges only after commit.
  // Single-threaded. Callbacks must not reenter sync or reset on this journal.
  // A checkpoint replaces the previous log atomically. Deltas append to it.
  using Write = std::function<bool(std::string_view)>;
  using Emit = std::function<bool(const Write&)>;
  using Store = std::function<bool(bool checkpoint, const Emit& emit)>;

  explicit RecoveryJournal(Editor& editor);
  ~RecoveryJournal();
  RecoveryJournal(const RecoveryJournal&) = delete;
  RecoveryJournal& operator=(const RecoveryJournal&) = delete;
  JournalResult sync(const DraftOrigin& origin, const Store& store);
  // Likewise, but a checkpoint is written by a thread of its own, from a snapshot within that budget: Pending. Later edits wait in
  // memory until poll() or the next edit finds it done and appends them. Meanwhile only that thread calls the store, which must stay
  // valid, and `done` once poll() has something to collect; once pending() is false it is the caller's again. Without a snapshot or a thread this is sync().
  JournalResult sync_behind(const DraftOrigin& origin, Store store, uint64_t budget, std::function<void()> done = {});
  JournalResult poll();
  bool pending() const { return job_ != nullptr; }
  void reset();  // Waits for the thread, which stops at its next block.

 private:
  struct Job;
  bool follows(const DraftOrigin& origin, const DraftOrigin& previous, uint64_t revision, uint64_t count, uint64_t added) const;
  JournalResult start(const DraftOrigin& origin, Store store, uint64_t budget, std::function<void()> done);
  JournalResult queue(const DraftOrigin& origin);

  Editor& editor_;
  DraftOrigin origin_, next_origin_;
  uint64_t revision_ = 0, hash_ = 0, count_ = 0, added_ = 0;
  std::unique_ptr<Job> job_;
};

}  // namespace markdow
