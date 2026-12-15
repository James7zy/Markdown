#pragma once
#include <atomic>
#include <thread>

#include "editor/editor.hpp"

namespace markdow {
enum class OpenState {
  Working, Opened, Consumed, Cancelled, Stale, Changed, Unavailable, ReadFailed,
  CopyFailed, InvalidText, BudgetExceeded, Failed
};

struct OpenResult {
  OpenState state;
  TextInputResult input{};
  platform::FileVersion version{};
};

// One candidate for a PieceTree editor. Keep the editor at its current address until destruction.
// Only the worker calls the opener. It must supply a fresh source for this path.
class DocumentOpen {
 public:
  using Opener = std::function<std::shared_ptr<const ByteSource>(const std::string&)>;
  DocumentOpen(Editor& editor, std::string path, uint64_t index_budget,
               Opener opener = platform::open_file_source);
  ~DocumentOpen();
  DocumentOpen(const DocumentOpen&) = delete;
  DocumentOpen& operator=(const DocumentOpen&) = delete;

  // Editing thread only. The preview is tentative, never a source for saving.
  std::shared_ptr<const std::string> preview();
  bool ready() const;
  void cancel();
  OpenResult poll();
};
}  // namespace markdow
