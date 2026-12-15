#include "editor/editor.hpp"

#include <algorithm>
#include <new>

#include "buffer/utf8.hpp"
#include "editor/recovery.hpp"

namespace markdow {

namespace {

bool is_continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }
char ascii_lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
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
  undo_.push_back({start, end - start, text.size(), version_});
  redo_.clear();
  version_ = next_version_++;
  last_edit_ = EditSpan{start, end - start, text.size()};
  ++revision_;
  const uint64_t at = start + text.size();
  place(inside_crlf(at) ? at - 1 : at, false);
  return EditResult::Ok;
}

EditResult Editor::insert(std::string_view text) {
  if (text.size() > kMaxPasteBytes || !is_valid_utf8(text)) return EditResult::Rejected;
  const std::string norm = normalise_breaks(text, eol_ == LineEnding::CrLf ? "\r\n" : "\n");
  if (norm.size() > kMaxPasteBytes) return EditResult::Rejected;
  return replace(sel_start(), sel_end(), norm);
}

EditResult Editor::newline() { return replace(sel_start(), sel_end(), eol_ == LineEnding::CrLf ? "\r\n" : "\n"); }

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
  const uint64_t size = buf_->size();
  const uint64_t n = needle.size();
  if (n == 0 || n > size - content_start_ || !is_valid_utf8(needle)) return false;
  const uint64_t last = size - n;  // last possible match start
  const auto eq = [match_case](char a, char b) { return match_case ? a == b : ascii_lower(a) == ascii_lower(b); };
  // "\r\n" is one character: a match may not start or end between its two bytes.
  const auto whole = [&](uint64_t at) { return !inside_crlf(at) && !inside_crlf(at + n); };
  // First / last match starting in [from, to]: chunks of kScanChunk starts, each read with n - 1 bytes of tail.
  const auto scan = [&](uint64_t from, uint64_t to) -> std::optional<uint64_t> {
    if (forward) {
      for (uint64_t at = from; at <= to; at += kScanChunk) {
        const uint64_t hi = std::min(to, at + kScanChunk - 1);  // last start in this chunk
        const std::string s = buf_->read(at, hi + n);
        for (auto it = s.begin();; ++it) {
          it = std::search(it, s.end(), needle.begin(), needle.end(), eq);
          if (it == s.end()) break;
          if (whole(at + static_cast<uint64_t>(it - s.begin()))) return at + static_cast<uint64_t>(it - s.begin());
        }
      }
    } else {
      for (uint64_t end = to + 1; end > from;) {  // starts in [lo, end)
        const uint64_t lo = end - from > kScanChunk ? end - kScanChunk : from;
        std::string s = buf_->read(lo, end - 1 + n);
        while (s.size() >= n) {
          const auto it = std::find_end(s.begin(), s.end(), needle.begin(), needle.end(), eq);
          if (it == s.end()) break;
          const uint64_t hit = lo + static_cast<uint64_t>(it - s.begin());
          if (whole(hit)) return hit;
          s.resize(static_cast<size_t>(hit - lo) + n - 1);  // look only at earlier starts
        }
        end = lo;
      }
    }
    return std::nullopt;
  };
  std::optional<uint64_t> hit;
  if (forward) {
    const uint64_t from = has_selection() ? sel_start() + 1 : caret_;
    if (from <= last) hit = scan(from, last);
    if (!hit && from > content_start_) hit = scan(content_start_, std::min(last, from - 1));  // wrap around once
  } else {
    const uint64_t start = sel_start();
    if (start > content_start_) hit = scan(content_start_, std::min(last, start - 1));
    if (!hit && start <= last) hit = scan(start, last);  // wrap around once
  }
  if (!hit) return false;
  anchor_ = *hit;
  caret_ = *hit + n;
  column_valid_ = false;
  return true;
}

bool Editor::goto_line(uint64_t line1) {
  if (line1 == 0 || line1 > buf_->line_count()) return false;
  place(*buf_->line_start(line1 - 1), false);
  return true;
}

}  // namespace markdow
