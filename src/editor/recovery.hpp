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

enum class JournalResult { Unchanged, Checkpoint, Delta, Failed };

class RecoveryJournal {
 public:
  // The store calls emit synchronously once, then acknowledges only after commit.
  // Single-threaded. Callbacks must not reenter sync or reset on this journal.
  // A checkpoint replaces the previous log atomically. Deltas append to it.
  using Write = std::function<bool(std::string_view)>;
  using Emit = std::function<bool(const Write&)>;
  using Store = std::function<bool(bool checkpoint, const Emit& emit)>;

  explicit RecoveryJournal(const Editor& editor) : editor_(editor) {}
  RecoveryJournal(const RecoveryJournal&) = delete;
  RecoveryJournal& operator=(const RecoveryJournal&) = delete;
  JournalResult sync(const DraftOrigin& origin, const Store& store);
  void reset() { revision_ = 0; }

 private:
  const Editor& editor_;
  DraftOrigin origin_;
  uint64_t revision_ = 0, hash_ = 0, count_ = 0, added_ = 0;
};

}  // namespace markdow
