#pragma once
#include <array>
#include <atomic>
#include <thread>
#include <functional>

#include "editor/editor.hpp"
#include "editor/literal_search.hpp"

namespace markdow {
enum class ReplaceState { Replaced, Unchanged, NotFound, SelectionChanged, ReadFailed, BudgetExceeded, Failed };
struct ReplaceResult {
  ReplaceState state;
  uint64_t count = 0;
};

// In order of priority. Style and Count depend on the text alone: their disk versions are ignored.
// A running Count is cancelled as soon as anything else is requested; ask again if it is still wanted.
enum class TaskKind { Search, Index, Parse, Style, Count };
enum class TaskState { Idle, Deferred, Started, Working, Published, Cancelled, Stale, Failed, SnapshotFailed };

struct TaskEvent {
  TaskState state;
  std::optional<TaskKind> kind{};
  std::optional<SnapshotError> error{};
};

// One editing thread owns this queue and its editor. Destroy the queue first.
// Only Work runs on the worker. Its arguments are borrowed for the duration of the call.
// Work must check the stop flag between chunks and never wait for the editing thread.
class DocumentTasks {
 public:
  using Disk = std::optional<platform::FileVersion>;
  using Publish = std::move_only_function<void() noexcept>;
  using Work = std::move_only_function<Publish(const ByteSource&, const std::atomic_bool&)>;

  DocumentTasks(Editor& editor, uint64_t snapshot_budget);
  ~DocumentTasks();
  DocumentTasks(const DocumentTasks&) = delete;
  DocumentTasks& operator=(const DocumentTasks&) = delete;

  // Replace queued and cancel active work of the same kind. Pass nullopt only for untitled documents.
  bool request(TaskKind kind, Disk saved_disk, Work work);
  // Invalid queries supersede previous searches too. A moved selection reports SelectionChanged.
  // The callback runs only on publication, and must obey the same rules as Publish.
  using FindDone = std::move_only_function<void(FindState) noexcept>;
  bool request_find(Disk saved_disk, std::string_view needle, bool match_case, bool forward, FindDone done);
  // Uses the same slot as Find. Single includes the current selection, All ignores its position.
  using ReplaceDone = std::move_only_function<void(ReplaceResult) noexcept>;
  // False rejects invalid input or allocation failure while queuing. The old search is cancelled in either case.
  bool request_replace(Disk saved_disk, std::string_view needle, std::string_view replacement, bool match_case,
                       bool all, ReplaceDone done, uint64_t node_budget = 32ull << 20);
  void cancel(TaskKind kind);
  void cancel_all();
  size_t pending() const;
  // Queued, running, or finished but not yet returned by pump(). Cancelled work stays busy until then.
  bool busy(TaskKind kind) const;
  bool ready() const;
  // Check for input first. Otherwise dispatch or collect at most one task, with freshly checked disk metadata.
  TaskEvent pump(bool input_pending, Disk disk_now);

 private:
  struct Request {
    uint64_t revision;
    Disk disk;
    Work work;
  };
  struct Active {
    TaskKind kind;
    DocumentSnapshot view;
    Work work;
    Publish publish;
    bool stale = false;
  };
  enum class Phase { Idle, Running, Ready, Closing };
  void run();

  Editor& editor_;
  uint64_t budget_;
  std::array<std::optional<Request>, 5> pending_;
  std::optional<Active> active_;
  std::atomic_bool cancelled_{false};
  std::atomic<Phase> phase_{Phase::Idle};
  std::thread worker_;
};
}  // namespace markdow
