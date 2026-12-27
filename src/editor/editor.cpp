#include "editor/editor.hpp"

#include <algorithm>
#include <new>

#include "buffer/utf8.hpp"
#include "editor/graphemes.hpp"
#include "editor/recovery.hpp"
#include "editor/literal_search.hpp"

namespace markdow {

namespace {

constexpr uint64_t kClusterReach = 1024;  // bytes looked at for one character, see graphemes.hpp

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
  run_ = Run::None;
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

// Clusters are found from a place where one surely starts: before an ASCII character, or as far back as we look.
uint64_t Editor::prev_char(uint64_t pos) const {
  if (pos <= content_start_) return content_start_;
  const auto ascii = [](char c) { return static_cast<unsigned char>(c) < 0x80; };
  const uint64_t near = std::max(content_start_, pos >= 2 ? pos - 2 : 0);
  if (const std::string s = buf_->read(near, pos); s.size() == 2 && ascii(s[0]) && ascii(s[1])) return s == "\r\n" ? pos - 2 : pos - 1;
  uint64_t from = std::max(content_start_, pos > kClusterReach ? pos - kClusterReach : 0);
  const std::string s = buf_->read(from, pos);
  size_t safe = 0;
  while (safe < s.size() && is_continuation(s[safe])) ++safe;
  for (size_t i = s.size() - 1; i > safe; --i) {
    if (!ascii(s[i]) || s[i] == '\n' || !ascii(s[i - 1])) continue;  // two in a row: no mark is between them
    safe = i;
    break;
  }
  return from + safe + last_grapheme(std::string_view(s).substr(safe));
}

uint64_t Editor::next_char(uint64_t pos) const {
  const uint64_t size = buf_->size();
  if (pos >= size) return size;
  const std::string near = buf_->read(pos, std::min(size, pos + 2));
  if (near.size() == 2 && static_cast<unsigned char>(near[0]) < 0x80 && static_cast<unsigned char>(near[1]) < 0x80) return pos + (near == "\r\n" ? 2 : 1);
  for (uint64_t reach = 64;; reach = kClusterReach) {
    const std::string s = buf_->read(pos, std::min(size, pos + reach));
    const size_t end = grapheme_end(s);
    if (end + 4 <= s.size() || pos + s.size() == size) return pos + end;  // not cut off by our own limit
    if (reach == kClusterReach) {
      size_t cut = std::min(end, s.size());
      while (cut > 1 && is_continuation(buf_->read(pos + cut, pos + cut + 1)[0])) --cut;
      return pos + cut;
    }
  }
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
  run_ = Run::None;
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

// Words are found by their bytes, in blocks: a line of Chinese text is one word and may be very long. Only where that ends is
// it brought to the edge of a character, as in a space with a mark on it.
void Editor::move_word_left(bool select) {
  uint64_t p = caret_;
  for (bool word = false, found = false; p > content_start_ && !found;) {  // skip separators, then the word
    const uint64_t from = std::max(content_start_, p > kScanChunk ? p - kScanChunk : 0);
    const std::string s = buf_->read(from, p);
    for (size_t i = s.size(); i > 0; --i, --p) {
      if (is_word(s[i - 1])) word = true;
      else if (word && (found = true)) break;
    }
  }
  place(p < caret_ ? prev_char(next_char(p)) : p, select);
}

void Editor::move_word_right(bool select) {
  const uint64_t size = buf_->size();
  uint64_t p = caret_;
  for (bool gap = false, found = false; p < size && !found;) {  // skip the word, then separators
    const std::string s = buf_->read(p, std::min(size, p + kScanChunk));
    for (size_t i = 0; i < s.size(); ++i, ++p) {
      if (!is_word(s[i])) gap = true;
      else if (gap && (found = true)) break;
    }
  }
  if (p < size) {
    const uint64_t next = next_char(p);
    if (prev_char(next) != p) p = next;
  }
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
  uint64_t at = offset_at_column(target, preferred_column_);
  if (at < line_content_end(target)) at = prev_char(next_char(at));  // not inside a character
  place(at, select, /*keep_column=*/true);
}

void Editor::move_line_start(bool select) { place(*buf_->line_start(caret_line()), select); }
void Editor::move_line_end(bool select) { place(line_content_end(caret_line()), select); }

void Editor::select_all() {
  select({content_start_, buf_->size()});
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
  undo_.push_back({span.start, span.removed, span.inserted, version_, {anchor_, caret_}, {}});
  redo_.clear();
  version_ = next_version_++;
  last_edit_ = span;
  ++revision_;
  place(caret, false);
  undo_.back().after = {anchor_, caret_};
}

void Editor::join(Run was, Run now) {
  if (undo_.size() > 1) {
    const Change& last = undo_[undo_.size() - 2];
    Change& c = undo_.back();
    const bool typed = now == Run::Word || now == Run::Gap;
    if (typed) c.joined = !c.removed_len && c.start == last.start + last.inserted_len && (was == Run::Word || (was == Run::Gap && now == was));
    else c.joined = was == now && (now == Run::Back ? c.start + c.removed_len : c.start) == last.start;
  }
  run_ = now;
}

void Editor::select(const Selection& s) {
  anchor_ = s.anchor;
  caret_ = s.caret;
  column_valid_ = false;
  run_ = Run::None;
}

void Editor::select_after(const Selection& s) {
  select(s);
  undo_.back().after = s;
}

std::string Editor::normalise(std::string_view text) const {
  return normalise_breaks(text, eol_ == LineEnding::CrLf ? "\r\n" : "\n");
}

namespace {
// After one of these the next word or clause starts.
bool ends_word(std::string_view c) {
  static constexpr std::string_view kMarks[] = {" ", "\t", "\u3000", "，", "。", "、", "；", "：", "！", "？", "…", "—",
                                                "”", "）", "》", "」", "』", "】"};
  return std::ranges::find(kMarks, c) != std::end(kMarks);
}
}  // namespace

EditResult Editor::insert_typed(std::string_view character) {
  const Run was = run_;
  const EditResult result = insert(character);
  if (result == EditResult::Ok) join(was, ends_word(character) ? Run::Gap : Run::Word);
  return result;
}

EditResult Editor::erase(uint64_t start, uint64_t end, Run run) {
  const Run was = run_;
  const EditResult result = replace(start, end, "");
  if (result == EditResult::Ok) join(was, run);
  return result;
}

EditResult Editor::insert(std::string_view text) {
  if (text.size() > kMaxPasteBytes || !is_valid_utf8(text)) return EditResult::Rejected;
  const std::string norm = normalise(text);
  if (norm.size() > kMaxPasteBytes) return EditResult::Rejected;
  return replace(sel_start(), sel_end(), norm);
}

namespace {
// The closing one of a pair, or 0. '*', '_' and '~' only go around a selection.
char closing(char open, bool around_selection) {
  switch (open) {
    case '(': return ')';
    case '[': return ']';
    case '{': return '}';
    case '"': case '`': return open;
    case '*': case '_': case '~': return around_selection ? open : 0;
    default: return 0;
  }
}
bool among(char c, std::string_view set) { return set.find(c) != set.npos; }
}  // namespace

char Editor::char_at(uint64_t pos) const {
  return pos >= content_start_ && pos < buf_->size() ? buf_->read(pos, pos + 1)[0] : 0;
}

EditResult Editor::type(std::string_view character) {
  if (character.size() != 1) return insert_typed(character);
  const char c = character[0];
  const char close = closing(c, has_selection());
  if (has_selection()) {
    const uint64_t from = sel_start(), to = sel_end();
    if (!close || buf_->line_of(from) != buf_->line_of(to)) return insert_typed(character);
    if (to - from > kMaxPasteBytes) return EditResult::Rejected;
    const Selection inside{anchor_ + 1, caret_ + 1};
    const EditResult result = replace(from, to, c + buf_->read(from, to) + close);
    if (result == EditResult::Ok) select_after(inside);
    return result;
  }

  const char before = caret_ > content_start_ ? char_at(caret_ - 1) : 0, after = char_at(caret_);
  if (c == after && among(c, ")]}\"`")) {
    place(caret_ + 1, false);
    return EditResult::NoChange;
  }
  const bool room = !after || among(after, " \t\r\n)]}");
  const bool starts = close != c || !before || among(before, " \t\r\n([{");  // a quote, not at the end of a word
  if (!close || !room || !starts || before == '\\') return insert_typed(character);
  const uint64_t inside = caret_ + 1;
  const EditResult result = replace(caret_, caret_, std::string{c, close});
  if (result == EditResult::Ok) select_after({inside, inside});
  return result;
}

EditResult Editor::backspace_pair() {
  if (has_selection() || caret_ == content_start_) return backspace();
  const char open = char_at(caret_ - 1), close = closing(open, false);
  if (!close || char_at(caret_) != close || char_at(caret_ - 2) == '\\') return backspace();
  return replace(caret_ - 1, caret_ + 1, "");
}

EditResult Editor::newline() { return replace(sel_start(), sel_end(), eol_ == LineEnding::CrLf ? "\r\n" : "\n"); }

namespace {
// Longer marks are not continued. The few bytes more tell whether one that starts before the limit is complete.
constexpr uint64_t kLongestMarks = 1024, kLook = kLongestMarks + 16;

// What a line starts with: indentation and quote marks, then perhaps a list mark and a task box.
struct LineMarks {
  size_t quote = 0;   // ends the last quote mark with the one blank that belongs to it
  size_t mark = 0;    // ends indentation and quote marks: where the list mark starts, if there is one
  size_t text = 0;    // of the list item, or the same: ends the list mark and its blanks, but not a task box
  size_t end = 0;     // of all marks and the blanks after them
  bool item = false;  // there is a list mark
  bool last = false;  // with the largest number in Markdown
  std::string next;   // the marks of the line after this one
};

LineMarks parse_marks(std::string_view s) {
  LineMarks m;
  const auto blank = [&](size_t at) { return at < s.size() && (s[at] == ' ' || s[at] == '\t'); };
  const auto skip = [&](size_t at) {
    while (blank(at)) ++at;
    return at;
  };

  size_t i = skip(0);
  while (i < s.size() && s[i] == '>') {
    m.quote = i + 1 + blank(i + 1);
    i = skip(i + 1);
  }
  m.next = s.substr(0, i);

  // A list mark with blanks after it; "- - -" and "* * *" are rules.
  const size_t mark = m.mark = i;
  size_t digits = i;
  while (digits < s.size() && s[digits] >= '0' && s[digits] <= '9') ++digits;
  if (digits > i && digits - i <= 9 && digits < s.size() && (s[digits] == '.' || s[digits] == ')') && blank(digits + 1)) {
    const unsigned long number = std::stoul(std::string(s.substr(i, digits - i)));
    m.item = true;
    m.last = number == 999'999'999;
    i = skip(digits + 1);
    m.next += std::to_string(number + 1).append(s.substr(digits, i - digits));
  } else if (i < s.size() && (s[i] == '-' || s[i] == '*' || s[i] == '+') && blank(i + 1)) {
    const std::string_view rest = s.substr(i);
    const bool rule = s[i] != '+' && rest.find_first_not_of(std::string{s[i], ' ', '\t'}) == rest.npos &&
                      std::ranges::count(rest, s[i]) >= 3;
    if (!rule) {
      m.item = true;
      i = skip(i + 1);
      m.next += s.substr(mark, i - mark);
    }
  }
  m.text = i;
  if (m.item && i + 3 < s.size() && s[i] == '[' && (s[i + 1] == ' ' || s[i + 1] == 'x' || s[i + 1] == 'X') &&
      s[i + 2] == ']' && blank(i + 3)) {
    const size_t box = i;
    i = skip(i + 3);
    m.next.append("[ ]").append(s.substr(box + 3, i - box - 3));
  }
  m.end = i;
  return m;
}
}  // namespace

EditResult Editor::newline_continued() {
  if (has_selection()) return newline();
  const uint64_t line = caret_line();
  const uint64_t start = std::max(*buf_->line_start(line), content_start_), end = line_content_end(line);
  const LineMarks m = parse_marks(buf_->read(start, std::min(end, start + kLook)));
  if ((!m.item && !m.quote) || m.end > kLongestMarks || caret_ < start + m.end) return newline();
  if (start + m.end == end) return replace(start + (m.item ? m.quote : 0), end, "");  // nothing in it: leave the list or quote
  if (m.last) return newline();
  return replace(caret_, caret_, (eol_ == LineEnding::CrLf ? "\r\n" : "\n") + m.next);
}

std::pair<uint64_t, uint64_t> Editor::selected_lines() const {
  const uint64_t first = *buf_->line_of(sel_start());
  uint64_t last = *buf_->line_of(sel_end());
  if (last > first && *buf_->line_start(last) == sel_end()) --last;  // the selection ends before that line
  return {first, last};
}

EditResult Editor::tab() {
  if (!has_selection()) {
    const uint64_t line = caret_line();
    const uint64_t start = std::max(*buf_->line_start(line), content_start_);
    const LineMarks m = parse_marks(buf_->read(start, std::min(line_content_end(line), start + kLook)));
    if (!m.item || m.end > kLongestMarks || caret_ > start + m.end) return insert("\t");
  }
  return indent(true);
}

namespace {
// Of the indentation behind the quote marks.
size_t indentation(std::string_view line, const LineMarks& m) {
  size_t columns = 0;
  for (size_t i = m.quote; i < m.mark; ++i) columns = line[i] == '\t' ? columns / 4 * 4 + 4 : columns + 1;
  return columns;
}
}  // namespace

bool Editor::in_list(uint64_t line, size_t columns) const {
  for (int left = 100; left > 0 && line > 0; --left) {
    const uint64_t start = std::max(*buf_->line_start(--line), content_start_);
    const std::string s = buf_->read(start, std::min(line_content_end(line), start + kLook));
    const LineMarks m = parse_marks(s);
    if (m.mark == s.size()) continue;  // blank
    const size_t here = indentation(s, m);
    if (m.item && here < columns) return true;
    if (!m.item && !here) return false;  // text at the margin ends every list
  }
  return false;
}

EditResult Editor::insert_code_block() {
  const std::string eol = eol_ == LineEnding::CrLf ? "\r\n" : "\n";
  const bool selected = has_selection();
  const auto [first, last] = selected_lines();
  const uint64_t base = std::max(*buf_->line_start(first), content_start_), end = line_content_end(last);
  const std::string head = buf_->read(base, std::min(line_content_end(first), base + kLook));
  const LineMarks marks = parse_marks(head);
  // Four columns are code already, where a fence is only text; unless they belong to a list item.
  const size_t columns = indentation(head, marks);
  const bool code = columns >= 4 && !in_list(first, columns);
  std::string prefix = marks.mark <= kLongestMarks ? head.substr(0, code ? marks.quote : marks.mark) : "";

  if (!selected) {
    const bool blank = base + marks.mark == end;
    if (!blank && !code && marks.item && marks.text <= kLongestMarks)  // the block belongs to the item
      for (size_t i = marks.mark; i < marks.text; ++i) prefix += head[i] == '\t' ? '\t' : ' ';
    const std::string open = (blank ? "" : eol) + prefix + "```" + eol + prefix;
    const uint64_t at = blank ? base : end;
    const EditResult result = replace(at, end, open + eol + prefix + "```");
    if (result == EditResult::Ok) select_after({at + open.size(), at + open.size()});
    return result;
  }

  if (end - base > kMaxPasteBytes) return EditResult::Rejected;
  const std::string text = buf_->read(base, end);
  size_t fence = 3;
  for (size_t at = 0; at < text.size();) {
    const size_t stop = std::min(text.find('\n', at), text.size());
    const std::string_view line = std::string_view(text).substr(at, stop - at);
    const size_t from = parse_marks(line.substr(0, kLook)).mark;
    const size_t run = std::min(line.find_first_not_of('`', from), line.size()) - from;
    if (run >= 3) fence = std::max(fence, run + 1);
    at = stop + 1;
  }
  const std::string marker(fence, '`'), open = prefix + marker + eol;
  const Selection moved{anchor_ + open.size(), caret_ + open.size()};
  const EditResult result = replace(base, end, open + text + eol + prefix + marker);
  if (result == EditResult::Ok) select_after(moved);
  return result;
}

EditResult Editor::outdent() { return indent(false); }

EditResult Editor::indent(bool more) {
  constexpr std::string_view kLevel = "    ";
  const uint64_t to = sel_end();
  const auto [first, last] = selected_lines();
  const uint64_t base = std::max(*buf_->line_start(first), content_start_);
  const uint64_t end = std::min(line_content_end(last), std::max(*buf_->line_start(last), base) + kLook);
  if (end - base > kMaxPasteBytes) return EditResult::Rejected;
  const std::string text = buf_->read(base, end);

  // Everything between the first and the last changed place becomes one replacement.
  std::string out;
  std::optional<size_t> begin;
  size_t done = 0;
  uint64_t anchor = anchor_, caret = caret_;
  const bool selected = has_selection();
  for (size_t at = 0; at <= text.size();) {
    const size_t stop = std::min(text.find('\n', at), text.size());
    std::string_view line = std::string_view(text).substr(at, stop - at);
    if (line.ends_with('\r')) line.remove_suffix(1);
    const LineMarks m = parse_marks(line.substr(0, kLook));
    const size_t place = at + m.quote;
    size_t removed = 0;
    if (more) {
      if (line.find_first_not_of(" \t", m.quote) == line.npos) removed = std::string::npos;  // blank
    } else {
      const std::string_view rest = line.substr(m.quote);
      while (removed < kLevel.size() && removed < rest.size() && rest[removed] == ' ') ++removed;
      if (removed < kLevel.size() && removed < rest.size() && rest[removed] == '\t') ++removed;
      if (!removed) removed = std::string::npos;
    }
    if (removed != std::string::npos) {
      if (!begin) begin = done = place;
      out.append(text, done, place - done);
      if (more) out += kLevel;
      done = place + removed;
      if (out.size() > kMaxPasteBytes) return EditResult::Rejected;
      const uint64_t here = base + place;
      const auto shift = [&](uint64_t old, uint64_t& now) {
        // At that very place: a selection from the line's start grows, any other keeps what it had.
        const bool stays = selected && (old == to || place == at);
        if (more && (old > here || (old == here && !stays))) now += kLevel.size();
        if (!more && old > here) now -= std::min<uint64_t>(old - here, removed);
      };
      shift(anchor_, anchor);
      shift(caret_, caret);
    }
    at = stop + 1;
  }
  if (!begin) return EditResult::NoChange;
  const EditResult result = replace(base + *begin, base + done, out);
  if (result == EditResult::Ok) select_after({anchor, caret});
  return result;
}

EditResult Editor::backspace() {
  if (has_selection()) return replace(sel_start(), sel_end(), "");
  if (caret_ == content_start_) return EditResult::NoChange;
  uint64_t start = prev_char(caret_);
  if (const std::string s = buf_->read(start, caret_); !deleted_whole(s)) {  // of a letter with marks, the last mark
    start = caret_ - 1;
    while (start > content_start_ && is_continuation(s[start - (caret_ - s.size())])) --start;
  }
  return erase(start, caret_, Run::Back);
}

EditResult Editor::delete_forward() {
  if (has_selection()) return replace(sel_start(), sel_end(), "");
  if (caret_ >= buf_->size()) return EditResult::NoChange;
  return erase(caret_, next_char(caret_), Run::Forward);
}

std::string Editor::selected_text() const { return buf_->read(sel_start(), sel_end()); }

EditResult Editor::cut(std::string* out) {
  if (!has_selection()) return EditResult::NoChange;
  *out = selected_text();
  return replace(sel_start(), sel_end(), "");
}

void Editor::span_of(const Change& c, bool undone) {
  const uint64_t removed = undone ? c.inserted_len : c.removed_len, inserted = undone ? c.removed_len : c.inserted_len;
  if (!last_edit_) {
    last_edit_ = EditSpan{c.start, removed, inserted};
    return;
  }
  // In the text between the two changes: from the first byte that either touched to the last one.
  const EditSpan& e = *last_edit_;
  const uint64_t start = std::min(e.start, c.start), end = std::max(e.start + e.inserted, c.start + removed);
  last_edit_ = EditSpan{start, e.removed + (end - start - e.inserted), end - start - removed + inserted};
}

bool Editor::undo() {
  if (undo_.empty()) return false;
  last_edit_.reset();
  for (bool more = true; more && buf_->undo() == EditStatus::Ok;) {
    const Change c = undo_.back();
    undo_.pop_back();
    redo_.push_back(c);
    redo_.back().version_before = version_;
    version_ = c.version_before;
    span_of(c, true);
    select(c.before);
    more = c.joined;
  }
  ++revision_;
  return true;
}

bool Editor::redo() {
  if (redo_.empty()) return false;
  last_edit_.reset();
  for (bool more = true; more && buf_->redo() == EditStatus::Ok;) {
    const Change c = redo_.back();
    redo_.pop_back();
    undo_.push_back(c);
    undo_.back().version_before = version_;
    version_ = c.version_before;
    span_of(c, false);
    select(c.after);
    more = !redo_.empty() && redo_.back().joined;
  }
  ++revision_;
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
  select({at, at + length});
}

bool Editor::goto_line(uint64_t line1) {
  if (line1 == 0 || line1 > buf_->line_count()) return false;
  place(*buf_->line_start(line1 - 1), false);
  return true;
}

}  // namespace markdow
