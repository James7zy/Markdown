#include "editor/editor.hpp"

namespace markdow {

// RED stub (MKD-50 part 1): compiles, does nothing.
Editor::Editor(std::unique_ptr<TextBuffer> buffer) : buf_(std::move(buffer)) { buf_->load(memory_source("")); }
void Editor::new_document() {}
bool Editor::open(std::shared_ptr<const ByteSource>) { return true; }
uint64_t Editor::caret_line() const { return 0; }
uint64_t Editor::caret_column() const { return 0; }
void Editor::set_caret(uint64_t, bool) {}
void Editor::move_left(bool) {}
void Editor::move_right(bool) {}
void Editor::move_word_left(bool) {}
void Editor::move_word_right(bool) {}
void Editor::move_lines(int64_t, bool) {}
void Editor::move_line_start(bool) {}
void Editor::move_line_end(bool) {}
void Editor::select_all() {}
EditResult Editor::insert(std::string_view) { return EditResult::NoChange; }
EditResult Editor::newline() { return EditResult::NoChange; }
EditResult Editor::backspace() { return EditResult::NoChange; }
EditResult Editor::delete_forward() { return EditResult::NoChange; }
std::string Editor::selected_text() const { return {}; }
EditResult Editor::cut(std::string*) { return EditResult::NoChange; }
bool Editor::undo() { return false; }
bool Editor::redo() { return false; }
bool Editor::find(std::string_view, bool, bool) { return false; }
bool Editor::goto_line(uint64_t) { return false; }

}  // namespace markdow
