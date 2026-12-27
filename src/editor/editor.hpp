// Editor core (ADR-0005 §5): caret, selection, edits, undo/redo, search and line endings over a TextBuffer.
// L3, OS-neutral. All offsets are bytes and always sit on UTF-8 character boundaries; "\r\n" is one step.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

#include "buffer/text_buffer.hpp"
#include "buffer/text_input.hpp"
#include "platform/platform.hpp"

namespace markdow {

struct RecoveredDraft;

enum class LineEnding : uint8_t { Lf, CrLf };
enum class EditResult : uint8_t { Ok, NoChange, Rejected };

// Single paste / insert limit (ADR-0004 §4); larger inputs are rejected explicitly.
inline constexpr uint64_t kMaxPasteBytes = 64ull << 20;

class DocumentSnapshot {
 public:
  const BufferSnapshot& bytes() const { return bytes_; }
  uint64_t revision() const { return revision_; }
  const std::optional<platform::FileVersion>& disk() const { return disk_; }

 private:
  friend class Editor;
  DocumentSnapshot(BufferSnapshot bytes, uint64_t revision, std::optional<platform::FileVersion> disk)
      : bytes_(std::move(bytes)), revision_(revision), disk_(disk) {}
  BufferSnapshot bytes_;
  uint64_t revision_;
  std::optional<platform::FileVersion> disk_;
};

class Editor {
 public:
  struct EditSpan {
    uint64_t start, removed, inserted;
  };
  uint64_t revision() const { return revision_; }
  const std::optional<EditSpan>& last_edit() const { return last_edit_; }

  // A fresh buffer lets open() commit only after every source read succeeds.
  using BufferFactory = std::function<std::unique_ptr<TextBuffer>()>;
  explicit Editor(BufferFactory make_buffer);

  bool open(std::shared_ptr<const ByteSource> src);
  // The caller has accepted this verified prefix, including any warning about its tail.
  bool restore(const RecoveredDraft& draft);
  TextInputResult last_open_result() const { return last_open_; }
  void new_document();
  const TextBuffer& buffer() const { return *buf_; }

  // Editing thread only. Pass the saved version on capture, the freshly checked version
  // before publishing, and nullopt only for an untitled document.
  std::expected<DocumentSnapshot, SnapshotError> snapshot(uint64_t budget,
                                                          std::optional<platform::FileVersion> saved_disk);
  // For the draft and for saving, which go on while others read. Never published, so it has no version. Each of the two
  // keeps one at most.
  std::expected<BufferSnapshot, SnapshotError> detached_snapshot(uint64_t budget) { return buf_->snapshot(budget); }
  bool is_current(const DocumentSnapshot& view, std::optional<platform::FileVersion> disk_now) const;

  // Byte offsets include the original UTF-8 signature. User operations start after it.
  uint64_t content_start() const { return content_start_; }
  uint64_t caret() const { return caret_; }
  uint64_t anchor() const { return anchor_; }
  uint64_t sel_start() const { return caret_ < anchor_ ? caret_ : anchor_; }
  uint64_t sel_end() const { return caret_ < anchor_ ? anchor_ : caret_; }
  bool has_selection() const { return caret_ != anchor_; }
  uint64_t caret_line() const;
  uint64_t caret_column() const;  // characters from the line start

  void set_caret(uint64_t offset, bool select);
  void move_left(bool select);
  void move_right(bool select);
  void move_word_left(bool select);
  void move_word_right(bool select);
  void move_up(bool select) { move_lines(-1, select); }
  void move_down(bool select) { move_lines(1, select); }
  void move_lines(int64_t delta, bool select);
  void move_line_start(bool select);
  void move_line_end(bool select);
  void move_doc_start(bool select) { set_caret(0, select); }
  void move_doc_end(bool select) { set_caret(buf_->size(), select); }
  void select_all();

  EditResult insert(std::string_view text);  // an undo step of its own
  // One character typed or from an input method: words, with the blanks after them, are one undo step (MKD-56).
  EditResult insert_typed(std::string_view character);
  // One character from the keyboard: brackets and quotes come in pairs (MKD-75). NoChange: only the caret moved.
  EditResult type(std::string_view character);
  EditResult newline();
  // Enter: a new line that goes on with the list item or quote of this one, or ends it when it is empty (MKD-75).
  EditResult newline_continued();
  // Tab and Shift+Tab: the lines of the selection, or the list item at whose marks the caret is; else a tab.
  EditResult tab();
  EditResult outdent();
  EditResult insert_code_block();  // around the lines of the selection, else an empty one here or below this line
  EditResult backspace();
  EditResult backspace_pair();  // both of an empty pair around the caret, else like backspace()
  EditResult delete_forward();
  std::string selected_text() const;
  EditResult cut(std::string* out);
  bool undo();  // a whole step; last_edit() then spans all of it
  bool redo();

  bool find(std::string_view needle, bool match_case, bool forward);
  bool goto_line(uint64_t line1);

  // Capacity of the editor's own change records, separate from the buffer's undo data.
  struct HistoryStorage {
    uint64_t undo, redo;
  };
  HistoryStorage history_bytes() const;

  bool dirty() const { return version_ != saved_version_; }
  void mark_saved() {
    saved_version_ = version_;
    run_ = Run::None;  // so that undo stops here
    last_edit_.reset();
    ++revision_;  // Save As can change the disk binding without changing any text.
  }
  LineEnding line_ending() const { return eol_; }

 private:
  friend class DocumentTasks;
  friend class DocumentOpen;
  void select_match(uint64_t at, uint64_t length) noexcept;
  struct Selection {
    uint64_t anchor, caret;
  };
  struct Change {
    uint64_t start;
    uint64_t removed_len;
    uint64_t inserted_len;
    uint64_t version_before;
    Selection before, after;  // what undo and redo give back
    bool joined = false;      // goes on with the step of the change before it
  };

  std::string normalise(std::string_view text) const;
  // What the last change was, if the next one can still join its step. Everything that moves the caret ends it.
  enum class Run { None, Word, Gap, Back, Forward };
  void record_change(EditSpan span, uint64_t caret);
  void join(Run was, Run now);  // the last change with the one before it, after was; the step goes on as now
  EditResult erase(uint64_t start, uint64_t end, Run run);
  void span_of(const Change& c, bool undone);  // adds it to last_edit_
  EditResult indent(bool more);
  std::pair<uint64_t, uint64_t> selected_lines() const;  // first and last
  bool in_list(uint64_t line, size_t columns) const;     // is that indentation the one of a list item above?
  void select(const Selection& s);
  void select_after(const Selection& s);  // also what a redo of the last edit gives back
  char char_at(uint64_t pos) const;       // 0 at the end and before the start
  EditResult replace(uint64_t start, uint64_t end, std::string_view text);
  bool inside_crlf(uint64_t pos) const;  // strictly between the "\r" and "\n" of a pair
  uint64_t prev_char(uint64_t pos) const;
  uint64_t next_char(uint64_t pos) const;
  uint64_t line_content_end(uint64_t line) const;  // before "\n" or "\r\n"
  uint64_t offset_at_column(uint64_t line, uint64_t column) const;
  uint64_t column_of(uint64_t offset) const;
  void place(uint64_t offset, bool select, bool keep_column = false);

  bool load_source(std::shared_ptr<const ByteSource> src, const RecoveredDraft* draft);
  void reset_state(LineEnding eol);
  BufferFactory make_buffer_;
  std::unique_ptr<TextBuffer> buf_;
  TextInputResult last_open_;
  uint64_t content_start_ = 0;
  uint64_t caret_ = 0;
  uint64_t anchor_ = 0;
  uint64_t preferred_column_ = 0;  // characters; computed lazily on the first vertical move
  bool column_valid_ = false;
  LineEnding eol_ = LineEnding::Lf;
  Run run_ = Run::None;
  std::vector<Change> undo_;
  std::vector<Change> redo_;  // version_before: the version the redo restores
  std::weak_ptr<const ByteSource> active_snapshot_;
  std::optional<EditSpan> last_edit_;
  uint64_t revision_ = 0;  // Monotonic across edits, history navigation and document changes.
  uint64_t version_ = 0;
  uint64_t next_version_ = 1;
  uint64_t saved_version_ = 0;
};

}  // namespace markdow
