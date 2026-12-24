#include "editor/editor.hpp"

#include <algorithm>
#include <new>

#include "buffer/utf8.hpp"
#include "editor/recovery.hpp"
#include "editor/literal_search.hpp"

namespace markdow {

namespace {

bool is_continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }
bool is_word(char c) {
  const auto u = static_cast<unsigned char>(c);
  return u >= 0x80 || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

// Normalises every line break in text ("\r\n", lone "\r", lone "\n") to eol.
std::string normalise_breaks(std::string_view text, std::string_view eol) {
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\r') {
      if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
      out += eol;
    } else if (text[i] == '\n') {
      out += eol;
    } else {
      out += text[i];
    }
  }
  return out;
}

constexpr uint64_t kScanChunk = 64u << 10;

}  // namespace

Editor::Editor(BufferFactory make_buffer) : make_buffer_(std::move(make_buffer)), buf_(make_buffer_()) {
  new_document();
}

void Editor::new_document() {
  buf_->load(memory_source(""));
  last_open_ = {};
  reset_state(LineEnding::Lf);
}

void Editor::reset_state(LineEnding eol) {
  eol_ = eol;
  content_start_ = last_open_.utf8_bom ? 3 : 0;
  caret_ = anchor_ = content_start_;
  preferred_column_ = 0;
  column_valid_ = false;
  std::vector<Change>().swap(undo_);
  std::vector<Change>().swap(redo_);
  version_ = saved_version_ = 0;
  last_edit_.reset();
  ++revision_;
}

Editor::HistoryStorage Editor::history_bytes() const {
  return {undo_.capacity() * sizeof(Change), redo_.capacity() * sizeof(Change)};
}

bool Editor::open(std::shared_ptr<const ByteSource> src) {
  return load_source(std::move(src), nullptr);
}

bool Editor::restore(const RecoveredDraft& draft) try {
  return load_source(draft.source, &draft);
} catch (const std::bad_alloc&) {
  return false;
}

bool Editor::load_source(std::shared_ptr<const ByteSource> src, const RecoveredDraft* draft) {
  auto input = src ? inspect_text(*src) : TextInputResult{TextInputError::ReadFailed};
  if (!draft) last_open_ = input;
  if (input.error != TextInputError::None) return false;
  auto eol = input.first_break_crlf ? LineEnding::CrLf : LineEnding::Lf;
  if (draft) {
    if (draft->bom && !input.utf8_bom) return false;
    if (draft->eol != LineEnding::Lf && draft->eol != LineEnding::CrLf) return false;
    input.utf8_bom = draft->bom;  // A leading U+FEFF can also be user text.
    eol = draft->eol;
  }
  auto candidate = make_buffer_();
  if (!candidate || !candidate->load(std::move(src))) {
    if (!draft) last_open_.error = TextInputError::ReadFailed;
    return false;
  }
  buf_ = std::move(candidate);
  last_open_ = input;
  reset_state(eol);
  if (draft) version_ = next_version_++;
  return true;
}

std::expected<DocumentSnapshot, SnapshotError> Editor::snapshot(
    uint64_t budget, std::optional<platform::FileVersion> saved_disk) {
  // Outstanding readers keep their slot across a reload, even if the result has gone stale.
  if (!active_snapshot_.expired()) return std::unexpected(SnapshotError::Busy);
  auto bytes = buf_->snapshot(budget);
  if (!bytes) return std::unexpected(bytes.error());
  active_snapshot_ = bytes->source;
  return DocumentSnapshot(std::move(*bytes), revision_, saved_disk);
}

bool Editor::is_current(const DocumentSnapshot& view, std::optional<platform::FileVersion> disk_now) const {
  if (view.revision() != revision_ || !view.bytes().source || active_snapshot_.lock() != view.bytes().source)
    return false;
  if (!view.disk()) return !disk_now;
  return disk_now && disk_now->state == platform::FileState::Present && view.disk()->matches(*disk_now);
}

// ---- positions -------------------------------------------------------------------------------

uint64_t Editor::prev_char(uint64_t pos) const {
  if (pos <= content_start_) return content_start_;
  const uint64_t from = pos >= 4 ? pos - 4 : 0;
  const std::string s = buf_->read(from, pos);
  uint64_t i = s.size() - 1;
  while (i > 0 && is_continuation(s[i])) --i;
  uint64_t p = from + i;
  if (s[i] == '\n' && i > 0 && s[i - 1] == '\r') --p;  // "\r\n" is one step
  else if (s[i] == '\n' && i == 0 && from > 0 && buf_->read(from - 1, from) == "\r") --p;
  return p;
}

uint64_t Editor::next_char(uint64_t pos) const {
  const uint64_t size = buf_->size();
  if (pos >= size) return size;
  const std::string s = buf_->read(pos, std::min(size, pos + 4));
  uint64_t i = 1;
  while (i < s.size() && is_continuation(s[i])) ++i;
  if (s[0] == '\r' && s.size() > 1 && s[1] == '\n') i = 2;
  return pos + i;
}

uint64_t Editor::line_content_end(uint64_t line) const {
  const auto next = buf_->line_start(line + 1);
  if (!next) return buf_->size();
  uint64_t end = *next - 1;  // at the "\n"
  if (end > 0 && buf_->read(end - 1, end) == "\r") --end;
  return end;
}

uint64_t Editor::column_of(uint64_t offset) const {
  const uint64_t line = *buf_->line_of(offset);
  const uint64_t start = std::max(content_start_, *buf_->line_start(line));
  uint64_t col = 0;
  for (uint64_t at = start; at < offset; at += kScanChunk) {
    const std::string s = buf_->read(at, std::min(offset, at + kScanChunk));
    for (char c : s) col += !is_continuation(c);
  }
  return col;
}

uint64_t Editor::offset_at_column(uint64_t line, uint64_t column) const {
  const uint64_t start = std::max(content_start_, *buf_->line_start(line));
  const uint64_t end = line_content_end(line);
  uint64_t col = 0;
  for (uint64_t at = start; at < end; at += kScanChunk) {
    const std::string s = buf_->read(at, std::min(end, at + kScanChunk));
    for (uint64_t i = 0; i < s.size(); ++i) {
      if (is_continuation(s[i])) continue;
      if (col == column) return at + i;
      ++col;
    }
  }
  return end;
}

bool Editor::inside_crlf(uint64_t pos) const {
  return pos > 0 && pos < buf_->size() && buf_->read(pos - 1, pos + 1) == "\r\n";
}

uint64_t Editor::caret_line() const { return *buf_->line_of(caret_); }
uint64_t Editor::caret_column() const { return column_of(caret_); }

void Editor::place(uint64_t offset, bool select, bool keep_column) {
  caret_ = std::max(content_start_, offset);
  if (!select) anchor_ = caret_;
  if (!keep_column) column_valid_ = false;
}

void Editor::set_caret(uint64_t offset, bool select) {
  offset = std::min(offset, buf_->size());
  // Snap back to a character boundary, and off the middle of "\r\n".
  while (offset > content_start_ && offset < buf_->size() && is_continuation(buf_->read(offset, offset + 1)[0])) --offset;
  if (inside_crlf(offset)) --offset;
  place(offset, select);
}

void Editor::move_left(bool select) {
  if (has_selection() && !select) return place(sel_start(), false);
  place(prev_char(caret_), select);
}

void Editor::move_right(bool select) {
  if (has_selection() && !select) return place(sel_end(), false);
  place(next_char(caret_), select);
}

void Editor::move_word_left(bool select) {
  uint64_t p = caret_;
  while (p > content_start_) {  // skip separators, then the word
    const uint64_t q = prev_char(p);
    if (is_word(buf_->read(q, q + 1)[0])) break;
    p = q;
  }
  while (p > content_start_) {
    const uint64_t q = prev_char(p);
    if (!is_word(buf_->read(q, q + 1)[0])) break;
    p = q;
  }
  place(p, select);
}

void Editor::move_word_right(bool select) {
  const uint64_t size = buf_->size();
  uint64_t p = caret_;
  while (p < size && is_word(buf_->read(p, p + 1)[0])) p = next_char(p);
  while (p < size && !is_word(buf_->read(p, p + 1)[0])) p = next_char(p);
  place(p, select);
}

void Editor::move_lines(int64_t delta, bool select) {
  const uint64_t line = caret_line();
  const uint64_t last = buf_->line_count() - 1;
  uint64_t target;
  if (delta < 0) target = static_cast<uint64_t>(-delta) > line ? 0 : line - static_cast<uint64_t>(-delta);
  else target = std::min(last, line + static_cast<uint64_t>(delta));
  if (target == line) {  // first/last line: go to its start/end like common editors
    place(delta < 0 ? *buf_->line_start(line) : line_content_end(line), select);
    return;
  }
  if (!column_valid_) {
    preferred_column_ = column_of(caret_);
    column_valid_ = true;
  }
  place(offset_at_column(target, preferred_column_), select, /*keep_column=*/true);
}

void Editor::move_line_start(bool select) { place(*buf_->line_start(caret_line()), select); }
void Editor::move_line_end(bool select) { place(line_content_end(caret_line()), select); }

void Editor::select_all() {
  anchor_ = content_start_;
  caret_ = buf_->size();
  column_valid_ = false;
}

// ---- editing ---------------------------------------------------------------------------------

EditResult Editor::replace(uint64_t start, uint64_t end, std::string_view text) {
  if (start < content_start_) return EditResult::Rejected;
  if (start == end && text.empty()) return EditResult::NoChange;
  if (buf_->replace(start, end, text) != EditStatus::Ok) return EditResult::Rejected;
  const uint64_t at = start + text.size();
  record_change({start, end - start, text.size()}, inside_crlf(at) ? at - 1 : at);
  return EditResult::Ok;
}

void Editor::record_change(EditSpan span, uint64_t caret) {
  undo_.push_back({span.start, span.removed, span.inserted, version_});
  redo_.clear();
  version_ = next_version_++;
  last_edit_ = span;
  ++revision_;
  place(caret, false);
}

std::string Editor::normalise(std::string_view text) const {
  return normalise_breaks(text, eol_ == LineEnding::CrLf ? "\r\n" : "\n");
}

EditResult Editor::insert(std::string_view text) {
  if (text.size() > kMaxPasteBytes || !is_valid_utf8(text)) return EditResult::Rejected;
  const std::string norm = normalise(text);
  if (norm.size() > kMaxPasteBytes) return EditResult::Rejected;
  return replace(sel_start(), sel_end(), norm);
}

EditResult Editor::newline() { return replace(sel_start(), sel_end(), eol_ == LineEnding::CrLf ? "\r\n" : "\n"); }

EditResult Editor::newline_continued() {
  // Longer marks are not continued. The few bytes more tell whether one that starts before the limit is complete.
  constexpr uint64_t kLongest = 1024, kLook = kLongest + 16;
  if (has_selection()) return newline();
  const uint64_t line = caret_line();
  const uint64_t start = std::max(*buf_->line_start(line), content_start_), end = line_content_end(line);
  const std::string s = buf_->read(start, std::min(end, start + kLook));
  const auto blank = [&](size_t at) { return at < s.size() && (s[at] == ' ' || s[at] == '\t'); };
  const auto skip = [&](size_t at) {
    while (blank(at)) ++at;
    return at;
  };

  // Indentation and quote marks. `quote` ends the last mark with the one blank that belongs to it.
  size_t i = skip(0), quote = 0;
  while (i < s.size() && s[i] == '>') {
    quote = i + 1 + blank(i + 1);
    i = skip(i + 1);
  }
  std::string next = s.substr(0, i);

  // A list mark with blanks after it; "- - -" and "* * *" are rules.
  const size_t mark = i;
  size_t digits = i;
  while (digits < s.size() && s[digits] >= '0' && s[digits] <= '9') ++digits;
  bool item = false, last = false;
  if (digits > i && digits - i <= 9 && (s[digits] == '.' || s[digits] == ')') && blank(digits + 1)) {
    const unsigned long number = std::stoul(s.substr(i, digits - i));
    item = true;
    last = number == 999'999'999;  // the largest one in Markdown
    i = skip(digits + 1);
    next += std::to_string(number + 1) + s.substr(digits, i - digits);
  } else if (i < s.size() && (s[i] == '-' || s[i] == '*' || s[i] == '+') && blank(i + 1)) {
    const std::string_view rest = std::string_view(s).substr(i);
    const bool rule = s[i] != '+' && rest.find_first_not_of(std::string{s[i], ' ', '\t'}) == rest.npos &&
                      std::ranges::count(rest, s[i]) >= 3;
    if (!rule) {
      item = true;
      i = skip(i + 1);
      next += s.substr(mark, i - mark);
    }
  }
  if (item && i + 3 < s.size() && s[i] == '[' && (s[i + 1] == ' ' || s[i + 1] == 'x' || s[i + 1] == 'X') &&
      s[i + 2] == ']' && blank(i + 3)) {
    const size_t box = i;
    i = skip(i + 3);
    next += "[ ]" + s.substr(box + 3, i - box - 3);
  }

  if ((!item && !quote) || i > kLongest || caret_ < start + i) return newline();
  if (start + i == end) return replace(start + (item ? quote : 0), end, "");  // nothing in it: leave the list or quote
  if (last) return newline();
  return replace(caret_, caret_, (eol_ == LineEnding::CrLf ? "\r\n" : "\n") + next);
}

EditResult Editor::tab() { return insert("\t"); }
EditResult Editor::outdent() { return EditResult::NoChange; }

EditResult Editor::backspace() {
  if (has_selection()) return replace(sel_start(), sel_end(), "");
  if (caret_ == content_start_) return EditResult::NoChange;
  return replace(prev_char(caret_), caret_, "");
}

EditResult Editor::delete_forward() {
  if (has_selection()) return replace(sel_start(), sel_end(), "");
  if (caret_ >= buf_->size()) return EditResult::NoChange;
  return replace(caret_, next_char(caret_), "");
}

std::string Editor::selected_text() const { return buf_->read(sel_start(), sel_end()); }

EditResult Editor::cut(std::string* out) {
  if (!has_selection()) return EditResult::NoChange;
  *out = selected_text();
  return replace(sel_start(), sel_end(), "");
}

bool Editor::undo() {
  if (undo_.empty() || buf_->undo() != EditStatus::Ok) return false;
  const Change c = undo_.back();
  undo_.pop_back();
  redo_.push_back({c.start, c.removed_len, c.inserted_len, version_});
  version_ = c.version_before;
  ++revision_;
  last_edit_ = EditSpan{c.start, c.inserted_len, c.removed_len};
  const uint64_t at = c.start + c.removed_len;
  place(inside_crlf(at) ? at - 1 : at, false);
  return true;
}

bool Editor::redo() {
  if (redo_.empty() || buf_->redo() != EditStatus::Ok) return false;
  const Change c = redo_.back();
  redo_.pop_back();
  undo_.push_back({c.start, c.removed_len, c.inserted_len, version_});
  version_ = c.version_before;
  ++revision_;
  last_edit_ = EditSpan{c.start, c.removed_len, c.inserted_len};
  const uint64_t at = c.start + c.inserted_len;
  place(inside_crlf(at) ? at - 1 : at, false);
  return true;
}

// ---- search ----------------------------------------------------------------------------------

bool Editor::find(std::string_view needle, bool match_case, bool forward) {
  struct Source final : ByteSource {
    explicit Source(const TextBuffer& b) : buffer(b) {}
    uint64_t size() const override { return buffer.size(); }
    bool read_at(uint64_t pos, std::span<char> out) const override { return buffer.read_exact(pos, out); }
    const TextBuffer& buffer;
  };
  const auto result = find_literal(Source(*buf_), {content_start_, anchor_, caret_}, needle, match_case, forward, {});
  if (result.state != FindState::Found) return false;
  select_match(result.offset, needle.size());
  return true;
}

void Editor::select_match(uint64_t at, uint64_t length) noexcept {
  anchor_ = at;
  caret_ = at + length;
  column_valid_ = false;
}

bool Editor::goto_line(uint64_t line1) {
  if (line1 == 0 || line1 > buf_->line_count()) return false;
  place(*buf_->line_start(line1 - 1), false);
  return true;
}

}  // namespace markdow
