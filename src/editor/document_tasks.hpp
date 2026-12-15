#pragma once
#include <atomic>
#include <functional>

#include "editor/editor.hpp"

namespace markdow {
enum class TaskKind { Search, Index, Parse };
enum class TaskState { Idle, Deferred, Started, Working, Published, Cancelled, Stale, Failed, SnapshotFailed };

struct TaskEvent {
  TaskState state;
  std::optional<TaskKind> kind{};
  std::optional<SnapshotError> error{};
};

class DocumentTasks {
 public:
  using Disk = std::optional<platform::FileVersion>;
  using Publish = std::move_only_function<void() noexcept>;
  using Work = std::move_only_function<Publish(const ByteSource&, const std::atomic_bool&)>;
  DocumentTasks(Editor&, uint64_t) {}
  bool request(TaskKind, Disk, Work) { return false; }
  void cancel(TaskKind) {}
  void cancel_all() {}
  size_t pending() const { return 0; }
  bool ready() const { return false; }
  TaskEvent pump(bool, Disk) { return {TaskState::Idle}; }
};
}  // namespace markdow
