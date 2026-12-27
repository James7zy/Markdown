#include "app/win32/text_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <dwrite_3.h>

namespace markdow::app {

namespace {

const wchar_t* const kFontCandidates[] = {L"Consolas", L"Cascadia Mono", L"Noto Sans Mono CJK SC", L"DejaVu Sans Mono",
                                          L"Courier New"};
const wchar_t* const kProseCandidates[] = {L"Microsoft YaHei UI", L"Segoe UI", L"Noto Sans CJK SC", L"DejaVu Sans"};

const wchar_t* first_installed(IDWriteFontCollection* fonts, std::span<const wchar_t* const> names) {
  for (const wchar_t* name : names) {
    UINT32 index = 0;
    BOOL exists = FALSE;
    if (fonts && SUCCEEDED(fonts->FindFamilyName(name, &index, &exists)) && exists) return name;
  }
  return names.front();
}

// Rows in proportion to their natural height, so that a larger heading keeps its distance too. The added height goes
// half above and half below the text.
bool space_rows(IDWriteFactory* dw, IDWriteTextFormat* format, float times) {
  Com<IDWriteTextLayout> probe;
  DWRITE_LINE_METRICS row{};
  UINT32 rows = 0;
  Com<IDWriteTextFormat2> spaced;
  if (FAILED(dw->CreateTextLayout(L"M", 1, format, 1000.0f, 1000.0f, probe.put())) ||
      FAILED(probe->GetLineMetrics(&row, 1, &rows)) || row.baseline <= 0 ||
      FAILED(format->QueryInterface(__uuidof(IDWriteTextFormat2), reinterpret_cast<void**>(spaced.put()))))
    return false;
  const DWRITE_LINE_SPACING spacing{DWRITE_LINE_SPACING_METHOD_PROPORTIONAL, times,
                                    1.0f + (times - 1.0f) * row.height / (2 * row.baseline), 0,
                                    DWRITE_FONT_LINE_GAP_USAGE_DEFAULT};
  return SUCCEEDED(spaced->SetLineSpacing(&spacing));
}

Com<IDWriteFont> regular_font(IDWriteFactory* dw, const std::wstring& name) {  // nothing if it is not installed
  Com<IDWriteFontCollection> fonts;
  Com<IDWriteFontFamily> family;
  Com<IDWriteFont> font;
  UINT32 index = 0;
  BOOL exists = FALSE;
  if (SUCCEEDED(dw->GetSystemFontCollection(fonts.put(), FALSE)) &&
      SUCCEEDED(fonts->FindFamilyName(name.c_str(), &index, &exists)) && exists &&
      SUCCEEDED(fonts->GetFontFamily(index, family.put())))
    family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, font.put());
  return font;
}

// Measured, because fonts with wide Chinese characters often do not say that they are of fixed pitch.
bool fixed_pitch(IDWriteFactory* dw, const std::wstring& name) {
  const auto font = regular_font(dw, name);
  Com<IDWriteFontFace> face;
  const UINT32 letters[] = {'i', 'M', '0'};
  UINT16 glyphs[3] = {};
  DWRITE_GLYPH_METRICS m[3] = {};
  return font && SUCCEEDED(font->CreateFontFace(face.put())) && SUCCEEDED(face->GetGlyphIndices(letters, 3, glyphs)) &&
         glyphs[0] && glyphs[1] && glyphs[2] && SUCCEEDED(face->GetDesignGlyphMetrics(glyphs, 3, m, FALSE)) &&
         m[0].advanceWidth > 0 && m[0].advanceWidth == m[1].advanceWidth && m[1].advanceWidth == m[2].advanceWidth;
}

const wchar_t* as_w(const std::u16string& s) { return reinterpret_cast<const wchar_t*>(s.c_str()); }

}  // namespace

bool TextView::init(HWND hwnd) {
  hwnd_ = hwnd;
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.put()))) return false;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                 reinterpret_cast<IUnknown**>(dw_.put()))))
    return false;
  // First installed candidate; DirectWrite's system fallback supplies CJK glyphs (Microsoft YaHei on Windows).
  Com<IDWriteFontCollection> fonts;
  dw_->GetSystemFontCollection(fonts.put(), FALSE);
  font_family_ = default_family_ = first_installed(fonts.p, kFontCandidates);
  prose_family_ = default_prose_ = first_installed(fonts.p, kProseCandidates);
  dpi_ = ::GetDpiForWindow(hwnd);
  if (!zoom(0)) return false;
  return true;
}

bool TextView::zoom(int steps) {
  return set_font_size(steps == 0 ? default_font_size_
                                  : std::clamp(font_size_ + static_cast<float>(steps), kMinFontSize, kMaxFontSize));
}

bool TextView::set_line_spacing(int percent) {
  const int before = std::exchange(spacing_, percent);
  if (set_font_size(font_size_) && (percent == 100 || spaced_)) return true;
  spacing_ = before;  // the system cannot do it: rows keep their height
  set_font_size(font_size_);
  return false;
}

void TextView::set_reading_width(int characters) {
  const auto first = top_row_ ? first_visible() : std::nullopt;
  reading_columns_ = characters;
  visible_.clear();
  keep_first(first);
}

bool TextView::set_source_font(const std::wstring& family) {
  if (!family.empty() && !fixed_pitch(dw_.p, family)) return false;
  const auto before = std::exchange(font_family_, family.empty() ? default_family_ : family);
  if (set_font_size(font_size_)) return true;
  font_family_ = before;
  return false;
}

bool TextView::set_reading_font(const std::wstring& family) {
  if (!family.empty() && !regular_font(dw_.p, family)) return false;
  const auto before = std::exchange(prose_family_, family.empty() ? default_prose_ : family);
  if (set_font_size(font_size_)) return true;
  prose_family_ = before;
  return false;
}

std::wstring TextView::dialog_name(bool source) const {
  const std::wstring& family = source ? font_family_ : prose_family_;
  const auto font = regular_font(dw_.p, family);
  Com<IDWriteLocalizedStrings> names;
  BOOL exists = FALSE;
  UINT32 index = 0;
  wchar_t locale[LOCALE_NAME_MAX_LENGTH] = {}, name[128] = {};
  if (!font || FAILED(font->GetInformationalStrings(DWRITE_INFORMATIONAL_STRING_WIN32_FAMILY_NAMES, names.put(), &exists)) ||
      !exists)
    return family;
  // The list shows the names in the system's language where a font has them.
  if (!::GetSystemDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) || FAILED(names->FindLocaleName(locale, &index, &exists)) ||
      !exists)
    if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists) index = 0;
  return SUCCEEDED(names->GetString(index, name, static_cast<UINT32>(std::size(name)))) ? name : family;
}

std::wstring TextView::family_of(const LOGFONTW& font) const {
  Com<IDWriteGdiInterop> gdi;
  Com<IDWriteFont> match;
  Com<IDWriteFontFamily> family;
  Com<IDWriteLocalizedStrings> names;
  UINT32 index = 0;
  BOOL english = FALSE;
  wchar_t name[128] = {};
  if (FAILED(dw_->GetGdiInterop(gdi.put())) || FAILED(gdi->CreateFontFromLOGFONT(&font, match.put())) ||
      FAILED(match->GetFontFamily(family.put())) || FAILED(family->GetFamilyNames(names.put())))
    return {};
  if (FAILED(names->FindLocaleName(L"en-us", &index, &english)) || !english) index = 0;
  return SUCCEEDED(names->GetString(index, name, static_cast<UINT32>(std::size(name)))) ? name : L"";
}

std::wstring TextView::drawn_family(uint64_t offset) const {
  for (const auto& l : visible_) {
    WCHAR family[128] = {};
    if (offset < l.start || offset >= l.shown_end || !l.layout) continue;
    l.layout->GetFontFamilyName(unit_at(l, offset), family, static_cast<UINT32>(std::size(family)));
    return family;
  }
  return {};
}

bool TextView::set_font_size(float size) {
  Com<IDWriteTextFormat> text_format, status_format;
  if (FAILED(dw_->CreateTextFormat(font_family_.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                   DWRITE_FONT_STRETCH_NORMAL, size, L"zh-cn", text_format.put())) ||
      FAILED(dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                   DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"zh-cn", status_format.put()))) {
    return false;  // keep the current formats; at start-up the window is not created
  }
  const auto first = top_row_ ? first_visible() : std::nullopt;
  font_size_ = size;
  format_ = std::move(text_format);
  status_format_ = std::move(status_format);
  status_format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  status_format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  const float times = static_cast<float>(spacing_) / 100.0f;
  spaced_ = spacing_ != 100 && space_rows(dw_.p, format_.p, times);
  // Measure one row and one character of the chosen font.
  Com<IDWriteTextLayout> probe;
  DWRITE_TEXT_METRICS m{};
  if (FAILED(dw_->CreateTextLayout(L"M", 1, format_.p, 1000.0f, 1000.0f, probe.put()))) probe = {};
  if (probe) probe->GetMetrics(&m);
  line_height_ = m.height > 0 ? m.height : font_size_ * 1.3f;
  {
    float px = 0, py = 0;
    DWRITE_HIT_TEST_METRICS hm{};
    hit_ok_ = probe && SUCCEEDED(probe->HitTestTextPosition(0, FALSE, &px, &py, &hm));
  }
  DWRITE_LINE_METRICS row{};
  UINT32 rows = 0;
  baseline_ = probe && SUCCEEDED(probe->GetLineMetrics(&row, 1, &rows)) ? row.baseline : 0;
  char_width_ = m.widthIncludingTrailingWhitespace > 0 ? m.widthIncludingTrailingWhitespace : font_size_ * 0.6f;
  format_->SetIncrementalTabStop(char_width_ * 4);
  // Reading text is proportional only where hit testing works; the monospace estimate needs a fixed pitch.
  reading_format_.reset();
  if (SUCCEEDED(dw_->CreateTextFormat(hit_ok_ ? prose_family_.c_str() : font_family_.c_str(), nullptr,
                                      DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                      size, L"zh-cn", reading_format_.put()))) {
    reading_format_->SetIncrementalTabStop(char_width_ * 4);
    if (spaced_) space_rows(dw_.p, reading_format_.p, times);
  }
  visible_.clear();
  keep_first(first);
  return true;
}

namespace {
constexpr D2D1_COLOR_F rgb(uint32_t c) {
  return {static_cast<float>(c >> 16 & 0xFF) / 255.0f, static_cast<float>(c >> 8 & 0xFF) / 255.0f,
          static_cast<float>(c & 0xFF) / 255.0f, 1.0f};
}
// back, text, selection, caret, bar, bar_text, code, link, dim
constexpr TextView::Palette kLight{rgb(0xFFFFFF), rgb(0x212121), rgb(0xADD1FF), rgb(0x000000), rgb(0xF0F0F0),
                                   rgb(0x4D4D4D), rgb(0x8C261A), rgb(0x0D59BF), rgb(0x737373),
                                   rgb(0x6A1B9A), rgb(0x2E6B34), rgb(0xF5F5F5)};
constexpr TextView::Palette kDark{rgb(0x1E1E1E), rgb(0xD4D4D4), rgb(0x203F60), rgb(0xFFFFFF), rgb(0x2D2D2D),
                                  rgb(0xC8C8C8), rgb(0xE0957B), rgb(0x6CB6FF), rgb(0x9A9A9A),
                                  rgb(0xC9A0F0), rgb(0x9CC79F), rgb(0x2B2B2B)};
}  // namespace

bool TextView::create_device() {
  if (rt_) return true;
  RECT rc;
  ::GetClientRect(hwnd_, &rc);
  const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(),
                                                  static_cast<float>(dpi_), static_cast<float>(dpi_));
  if (FAILED(d2d_->CreateHwndRenderTarget(
          props, D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top)),
          rt_.put())))
    return false;
  const Palette& c = dark_ ? kDark : kLight;
  rt_->CreateSolidColorBrush(c.text, text_brush_.put());
  rt_->CreateSolidColorBrush(c.selection, sel_brush_.put());
  rt_->CreateSolidColorBrush(c.caret, caret_brush_.put());
  rt_->CreateSolidColorBrush(c.bar, status_brush_.put());
  rt_->CreateSolidColorBrush(c.bar_text, status_text_brush_.put());
  rt_->CreateSolidColorBrush(c.code, code_brush_.put());
  rt_->CreateSolidColorBrush(c.link, link_brush_.put());
  rt_->CreateSolidColorBrush(c.dim, dim_brush_.put());
  rt_->CreateSolidColorBrush(c.heading, heading_brush_.put());
  rt_->CreateSolidColorBrush(c.quote, quote_brush_.put());
  rt_->CreateSolidColorBrush(c.code_back, code_back_brush_.put());
  visible_.clear();  // layouts made before the device lack the style brushes
  return true;
}

void TextView::discard_device() {
  text_brush_.reset();
  sel_brush_.reset();
  caret_brush_.reset();
  status_brush_.reset();
  status_text_brush_.reset();
  code_brush_.reset();
  link_brush_.reset();
  dim_brush_.reset();
  heading_brush_.reset();
  quote_brush_.reset();
  code_back_brush_.reset();
  bitmaps_.clear();
  rt_.reset();
}

void TextView::set_dark(bool dark) {
  if (dark == dark_) return;
  dark_ = dark;
  discard_device();  // the next paint makes the brushes, and the layouts that refer to them, again
  if (hwnd_) ::InvalidateRect(hwnd_, nullptr, FALSE);
}

TextView::Palette TextView::painted() const {
  const auto of = [](const Com<ID2D1SolidColorBrush>& brush) { return brush ? brush->GetColor() : D2D1_COLOR_F{}; };
  return {dark_ ? kDark.back : kLight.back, of(text_brush_), of(sel_brush_), of(caret_brush_), of(status_brush_),
          of(status_text_brush_), of(code_brush_), of(link_brush_), of(dim_brush_), of(heading_brush_),
          of(quote_brush_), of(code_back_brush_)};
}

void TextView::resize(UINT w, UINT h) {
  width_px_ = w;
  height_px_ = h;
  if (rt_) rt_->Resize(D2D1::SizeU(w, h));
  visible_.clear();
}

void TextView::set_dpi(UINT dpi) {
  dpi_ = dpi;
  if (rt_) rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  visible_.clear();
}

void TextView::set_wrap(bool on) {
  wrap_ = on;
  top_row_ = 0;
  shift_ = 0;
  visible_.clear();
}

void TextView::set_line_numbers(bool on) {
  const auto first = top_row_ ? first_visible() : std::nullopt;
  numbers_ = on;
  visible_.clear();
  keep_first(first);
}

void TextView::keep_first(std::optional<uint64_t> first) {
  Layout l;
  if (!first || !make_layout(top_line_, &l)) return;
  // The line may wrap elsewhere now: keep the text of its top row there, to the nearest row.
  const int64_t unit = unit_at(l, *first);
  const auto starts = row_starts(l);
  const auto nearest = std::ranges::min_element(starts, {}, [&](uint32_t start) { return std::abs(start - unit); });
  top_row_ = static_cast<uint32_t>(nearest - starts.begin());
}

int TextView::number_columns() const {
  if (!numbers_ || reading_ || !ed_) return 0;
  int digits = 1;
  for (auto n = ed_->buffer().line_count(); n >= 10; n /= 10) ++digits;
  digits = std::max(digits, 3);  // so the text does not move at line 10 and 100
  return window_width() - 2 * kMargin - static_cast<float>(digits + 1) * char_width_ < 20 * char_width_ ? 0 : digits;
}

float TextView::text_left() const {
  if (narrowed()) return std::max(kMargin, (window_width() - reading_columns_ * char_width_) / 2);
  const int columns = number_columns();
  return kMargin + (columns ? static_cast<float>(columns + 1) * char_width_ : 0);
}

void TextView::draw_number(uint64_t line, float ly, bool current) {
  const std::wstring text = std::to_wstring(line + 1);
  const float right = text_left() - char_width_, left = right - static_cast<float>(text.size()) * char_width_;
  const auto box = D2D1::RectF(left, ly, right + char_width_ / 2, ly + line_height_);
  rt_->DrawText(text.c_str(), static_cast<UINT32>(text.size()), format_.p, box, current ? text_brush_.p : dim_brush_.p,
                D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL);
  drawn_numbers_.push_back({std::stoull(text), current, box.left, right, box.top});
}

float TextView::max_visible_layout_width() const {
  float w = 0;
  for (const auto& l : visible_) {
    DWRITE_TEXT_METRICS m{};
    if (l.layout && SUCCEEDED(l.layout->GetMetrics(&m))) w = std::max(w, m.widthIncludingTrailingWhitespace);
  }
  return w;
}

float TextView::layout_width() const {
  float w = window_width() - text_left() - kMargin;
  if (narrowed()) w = std::min(w, reading_columns_ * char_width_);
  return std::max(w, char_width_ * 4);
}

uint64_t TextView::last_whole_line() const {
  const float area = area_height();
  size_t i = visible_.size();
  while (i > 1 && visible_y_[i - 1] + visible_[i - 1].height > area) --i;
  return i ? visible_[i - 1].line : top_line_;
}

float TextView::area_height() const {
  return static_cast<float>(height_px_) * 96.0f / static_cast<float>(dpi_) - kStatusHeight;
}

int TextView::page_rows() const {
  return std::max(1, static_cast<int>(area_height() / line_height_));
}

bool TextView::make_layout(uint64_t line, Layout* out, uint64_t reach) {
  const TextBuffer& b = ed_->buffer();
  const auto raw_start = b.line_start(line);
  if (!raw_start) return false;
  const auto start = std::max(*raw_start, ed_->content_start());
  uint64_t end = b.size();
  if (const auto next = b.line_start(line + 1)) {
    end = *next - 1;
    if (end > start && b.read(end - 1, end) == "\r") --end;
  }
  out->line = line;
  out->start = start;
  // Without wrapping, about three window widths of text from where the view is moved to are enough; Wine
  // draws nothing for glyph runs wider than ~16k px, and the fallback hit test is quadratic in the line length.
  const bool want_wrap = wraps();
  const uint64_t cells = static_cast<uint64_t>((shift() + layout_width()) / std::max(1.0f, char_width_));
  const uint64_t cap = want_wrap ? kMaxRenderedLineBytes : std::clamp<uint64_t>(std::max(3 * cells, reach > start ? reach - start : 0) + 64, 256, kMaxRenderedLineBytes);
  out->truncated = end - start > cap;
  out->shown_end = out->truncated ? start + cap : end;
  std::string bytes = b.read(start, out->shown_end);
  if (out->truncated) {  // cut on a character boundary
    while (!bytes.empty() && (static_cast<unsigned char>(bytes.back()) & 0xC0) == 0x80) bytes.pop_back();
    if (!bytes.empty() && static_cast<unsigned char>(bytes.back()) >= 0xC0) bytes.pop_back();
    out->shown_end = start + bytes.size();
  }
  out->text = decode_line(bytes);
  std::u16string shown = out->text.text;
  if (out->truncated) shown += u"  …";
  const bool wrap = want_wrap && !out->truncated;
  IDWriteTextFormat* format = reading_ && reading_format_ ? reading_format_.p : format_.p;
  if (FAILED(dw_->CreateTextLayout(as_w(shown), static_cast<UINT32>(shown.size()), format,
                                   wrap ? layout_width() : 1.0e7f, 1.0e7f, out->layout.put())))
    return false;
  out->layout->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
  if (!runs_.empty()) apply_styles(*out);
  DWRITE_TEXT_METRICS m{};
  out->layout->GetMetrics(&m);
  out->height = std::max(m.height, line_height_);
  if (!figures_.empty())
    if (const auto at = figure_at(*out)) out->height = at->row;
  return true;
}

void TextView::set_reading(std::span<const md::StyleRun> runs) {
  reading_ = true;
  runs_ = runs;
  visible_.clear();
}

void TextView::set_figures(std::span<const md::Figure> figures, std::span<const md::Picture> pictures) {
  figures_ = figures;
  pictures_ = pictures.first(std::min(pictures.size(), figures.size()));
  bitmaps_.clear();
}

std::optional<TextView::Place> TextView::figure_at(const Layout& l) {
  // The figure whose rows may hold this line is the last one starting at or before it.
  const auto it = std::upper_bound(figures_.begin(), figures_.end(), l.start,
                                   [](uint64_t start, const md::Figure& f) { return start < f.line; });
  if (it == figures_.begin()) return std::nullopt;
  const auto& f = *(it - 1);
  const auto k = static_cast<size_t>(it - 1 - figures_.begin());
  const auto first = ed_->buffer().line_of(f.line);
  if (k >= pictures_.size() || !first || l.line < *first || l.line - *first >= f.rows) return std::nullopt;
  // 20 DIP rows at the default size, scaled with the font, at most 640 wide, and shrunk to the free width. The
  // line spacing is for text: it changes neither the picture nor the height of its rows.
  const auto& size = pictures_[k].size;
  Place at{k, *first, 0, 0, 0, natural_height()};
  float cy = 0, h = 0;
  pos_of(l, static_cast<uint32_t>(l.text.text.size()), &at.x, &cy, &h);
  if (!l.text.text.empty()) at.x += char_width_;
  const float scale = at.row / 20.0f * std::min(1.0f, 640.0f / static_cast<float>(size.width));
  at.w = static_cast<float>(size.width) * scale;
  at.h = static_cast<float>(size.height) * scale;
  const float room = layout_width() - at.x, rows = static_cast<float>(f.rows);
  if (room <= 0) return std::nullopt;
  const bool shrunk = at.w > room;
  if (shrunk) at.h *= room / at.w, at.w = room;
  if (at.h > rows * at.row) at.w *= rows * at.row / at.h, at.h = rows * at.row;  // taller than its rows (at most 24)
  else if (shrunk) at.row = std::max(1.0f, at.h / rows);  // no gap below it
  return at;
}

void TextView::draw_figure(const Layout& l, float ly) {
  const auto at = figure_at(l);
  if (!at || (l.line != at->first && l.line != top_line_)) return;  // once, from its first visible row
  const auto& picture = pictures_[at->index];
  if (bitmaps_.size() != pictures_.size()) bitmaps_.resize(pictures_.size());
  auto& bitmap = bitmaps_[at->index];
  if (!bitmap) {
    const auto props = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
    if (FAILED(rt_->CreateBitmap(D2D1::SizeU(picture.size.width, picture.size.height), picture.bgra.data(),
                                 picture.size.width * 4, props, bitmap.put())))
      return;
  }
  const float top = ly - static_cast<float>(l.line - at->first) * at->row, left = text_x() + at->x;
  rt_->DrawBitmap(bitmap.p, D2D1::RectF(left, top, left + at->w, top + at->h), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
  const auto rows = figures_[at->index].rows;
  drawn_.push_back({picture.size, at->h <= static_cast<float>(rows) * at->row + 0.01f && at->x + at->w <= layout_width() + 0.01f,
                    at->w, at->h, top + at->h, at->first + rows});
}

std::vector<std::vector<float>> TextView::bars() const {
  std::vector<std::vector<float>> found;
  for (const auto& l : visible_) {
    UINT32 count = 0;
    if (!l.layout) continue;
    l.layout->GetClusterMetrics(nullptr, 0, &count);
    std::vector<DWRITE_CLUSTER_METRICS> clusters(count);
    if (!count || FAILED(l.layout->GetClusterMetrics(clusters.data(), count, &count))) continue;
    std::vector<float> at;
    float x = 0;
    size_t unit = 0;
    for (const auto& c : clusters) {
      if (unit < l.text.text.size() && (l.text.text[unit] == u'|' || l.text.text[unit] == u'+')) at.push_back(x);
      x += c.width;
      unit += c.length;
    }
    if (!at.empty()) found.push_back(std::move(at));
  }
  return found;
}

float TextView::wrapped_pitch() {
  if (visible_.empty()) return 0;
  const auto tops = row_tops(visible_[0]);
  return tops.size() > 1 ? tops[1] - tops[0] : 0;
}

std::optional<float> TextView::top_of(uint64_t line) const {
  for (size_t i = 0; i < visible_y_.size() && i < visible_.size(); ++i)
    if (visible_[i].line == line) return visible_y_[i];
  return std::nullopt;
}

void TextView::set_source() {
  set_figures({}, {});
  reading_ = false;
  runs_ = {};
  visible_.clear();
}

// Tables are padded for wide characters of two columns, but another font draws them, with a width of its own.
void TextView::align_columns(Layout& l, DWRITE_TEXT_RANGE table) {
  const std::u16string_view text = std::u16string_view(l.text.text).substr(table.startPosition, table.length);
  if (std::ranges::none_of(text, [](char16_t c) { return c >= 0x1100; })) return;  // no wide one, nor half of one
  Com<IDWriteTextLayout1> layout;
  UINT32 count = 0;
  l.layout->GetClusterMetrics(nullptr, 0, &count);
  std::vector<DWRITE_CLUSTER_METRICS> clusters(count);
  if (!count || FAILED(l.layout->GetClusterMetrics(clusters.data(), count, &count)) ||
      FAILED(l.layout->QueryInterface(__uuidof(IDWriteTextLayout1), reinterpret_cast<void**>(layout.put()))))
    return;
  DWRITE_TEXT_RANGE same{0, 0};  // neighbours of the same width are set together
  float width = 0, columns = 0;
  const auto set = [&] {
    const float want = columns * char_width_;
    if (!same.length || width <= 0) return;
    if (width > want) layout->SetFontSize(font_size_ * want / width, same);
    else layout->SetCharacterSpacing(0, want - width, 0, same);
  };
  uint32_t at = 0;
  for (const auto& c : clusters) {
    const DWRITE_TEXT_RANGE here{at, c.length};
    at += c.length;
    if (here.startPosition < table.startPosition || at > table.startPosition + table.length) continue;
    float own = 0;
    bool any = false;
    for (uint32_t i = here.startPosition; i < at; ++i) {
      uint32_t point = l.text.text[i];
      if (point >= 0xD800 && point <= 0xDBFF && i + 1 < at) point = 0x10000 + ((point - 0xD800) << 10) + (l.text.text[++i] - 0xDC00u);
      const bool two = md::wide(point);
      any = any || two || point == 0xFE0F;  // which makes an emoji of a sign, and counts as its second column
      own += two ? 2.0f : 1.0f;
    }
    if (!any) continue;
    if (same.length && same.startPosition + same.length == here.startPosition && own == columns && c.width == width) {
      same.length += here.length;
      continue;
    }
    set();
    same = here, width = c.width, columns = own;
  }
  set();
}

void TextView::apply_styles(Layout& l) {
  using K = md::Kind;
  DWRITE_TEXT_RANGE table{0, 0};
  for (const auto& run : md::runs_in(runs_, static_cast<uint32_t>(l.start), static_cast<uint32_t>(l.shown_end))) {
    const uint32_t us = unit_at(l, run.begin), ue = unit_at(l, std::min<uint64_t>(run.end, l.shown_end));
    if (ue <= us) continue;
    const DWRITE_TEXT_RANGE range{us, ue - us};
    IDWriteTextLayout* t = l.layout.p;
    const auto effect = [&](const Com<ID2D1SolidColorBrush>& brush) {
      if (brush) t->SetDrawingEffect(brush.p, range);
    };
    switch (run.kind) {
      case K::Heading: {
        t->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range);
        // Larger rows only where hit testing measures them; the grid estimate assumes one row height.
        static constexpr float kScale[] = {1.0f, 1.6f, 1.4f, 1.25f, 1.1f};  // levels 5 and 6: body size
        if (!reading_) effect(heading_brush_);  // one row height in the source, so only weight and colour
        else if (hit_ok_ && run.value < std::size(kScale)) t->SetFontSize(font_size_ * kScale[run.value], range);
        break;
      }
      case K::Strong: t->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range); break;
      case K::Emphasis: t->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, range); break;
      case K::Strike: t->SetStrikethrough(TRUE, range); break;
      case K::Code:
      case K::CodeLine:
        t->SetFontFamilyName(font_family_.c_str(), range);
        effect(code_brush_);
        break;
      case K::Link:
        if (reading_) t->SetUnderline(TRUE, range);
        effect(link_brush_);
        break;
      case K::Table:  // padded columns need a fixed pitch
        t->SetFontFamilyName(font_family_.c_str(), range);
        table = range;
        break;
      case K::Header: t->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range); break;
      case K::Image: effect(reading_ ? dim_brush_ : link_brush_); break;
      case K::Quote: effect(reading_ ? dim_brush_ : quote_brush_); break;
      case K::Mark: t->SetStrikethrough(FALSE, range); [[fallthrough]];  // a line through "~~" hides it
      case K::Rule: effect(dim_brush_); break;
      default: break;
    }
  }
  if (table.length) align_columns(l, table);  // once the fonts are known
}

TextView::Format TextView::format_at(uint64_t offset) const {
  Format f;
  for (const auto& l : visible_) {
    if (offset < l.start || offset >= l.shown_end || !l.layout) continue;
    const uint32_t unit = unit_at(l, offset);
    IDWriteTextLayout* t = l.layout.p;
    DWRITE_FONT_WEIGHT weight{};
    DWRITE_FONT_STYLE style{};
    BOOL strike = FALSE, underline = FALSE;
    FLOAT size = 0;
    WCHAR family[128] = {};
    Com<IUnknown> drawn;
    t->GetFontWeight(unit, &weight);
    t->GetFontStyle(unit, &style);
    t->GetStrikethrough(unit, &strike);
    t->GetUnderline(unit, &underline);
    t->GetFontSize(unit, &size);
    t->GetFontFamilyName(unit, family, static_cast<UINT32>(std::size(family)));
    t->GetDrawingEffect(unit, drawn.put());
    f.found = true;
    f.bold = weight >= DWRITE_FONT_WEIGHT_SEMI_BOLD;
    f.italic = style != DWRITE_FONT_STYLE_NORMAL;
    f.strike = strike;
    f.underline = underline;
    f.large = size > font_size_ + 0.5f;
    f.mono = font_family_ == family;
    f.code = f.mono && code_brush_ && drawn.p == static_cast<IUnknown*>(code_brush_.p);
    const auto drawn_with = [&](const Com<ID2D1SolidColorBrush>& b) { return b && drawn.p == static_cast<IUnknown*>(b.p); };
    f.dim = drawn_with(dim_brush_);
    f.link = drawn_with(link_brush_);
    f.heading = drawn_with(heading_brush_);
    f.quote = drawn_with(quote_brush_);
    f.back = std::ranges::any_of(backs_, [&](md::Span s) { return offset >= s.begin && offset < s.end; });
    break;
  }
  return f;
}

float TextView::first_baseline(const Layout& l) const {  // lower where characters of a higher font are in the row
  UINT32 count = 0;
  l.layout->GetLineMetrics(nullptr, 0, &count);
  std::vector<DWRITE_LINE_METRICS> rows(count);
  return count && SUCCEEDED(l.layout->GetLineMetrics(rows.data(), count, &count)) ? rows[0].baseline : baseline_;
}

std::vector<uint32_t> TextView::row_starts(const Layout& l) {
  UINT32 count = 0;
  l.layout->GetLineMetrics(nullptr, 0, &count);
  std::vector<DWRITE_LINE_METRICS> lm(std::max<UINT32>(count, 1));
  l.layout->GetLineMetrics(lm.data(), static_cast<UINT32>(lm.size()), &count);
  std::vector<uint32_t> starts{0};
  for (UINT32 i = 0; i + 1 < count; ++i) starts.push_back(starts.back() + lm[i].length);
  return starts;
}

std::optional<uint64_t> TextView::first_visible() {
  Layout l;
  if (!make_layout(top_line_, &l)) return std::nullopt;
  const auto starts = row_starts(l);
  return offset_at(l, starts[std::min<size_t>(top_row_, starts.size() - 1)]);
}

std::vector<float> TextView::row_tops(Layout& l) {
  UINT32 count = 0;
  l.layout->GetLineMetrics(nullptr, 0, &count);
  std::vector<DWRITE_LINE_METRICS> lm(std::max<UINT32>(count, 1));
  l.layout->GetLineMetrics(lm.data(), static_cast<UINT32>(lm.size()), &count);
  std::vector<float> tops;
  float y = 0;
  for (UINT32 i = 0; i < count; ++i) {
    tops.push_back(y);
    y += lm[i].height;
  }
  if (tops.empty()) tops.push_back(0);
  return tops;
}

uint32_t TextView::unit_at(const Layout& l, uint64_t offset) const {
  if (offset <= l.start) return 0;
  if (offset >= l.shown_end) return static_cast<uint32_t>(l.text.text.size());
  return l.text.unit_of(offset - l.start);
}

uint64_t TextView::offset_at(const Layout& l, uint32_t unit) const {
  const uint32_t u = std::min<uint32_t>(unit, static_cast<uint32_t>(l.text.text.size()));
  return l.start + l.text.byte_at[u];
}

float TextView::cells_x(const Layout& l, uint32_t unit) const {
  float cells = 0;
  for (uint32_t i = 0; i < unit && i < l.text.text.size(); ++i) {
    const char16_t c = l.text.text[i];
    if (c >= 0xDC00 && c <= 0xDFFF) continue;  // low surrogate: counted with its pair
    cells += c == u'\t' ? 4.0f : (c >= 0x1100 && (c < 0xA4D0 || (c >= 0xAC00 && c < 0xD7A4) || c >= 0xF900)) || (c >= 0xD800 && c <= 0xDBFF) ? 2.0f : 1.0f;
  }
  return cells * char_width_;
}

void TextView::pos_of(const Layout& l, uint32_t unit, float* x, float* y, float* h) const {
  DWRITE_HIT_TEST_METRICS m{};
  if (hit_ok_ && SUCCEEDED(l.layout->HitTestTextPosition(unit, FALSE, x, y, &m))) {
    *h = std::min(m.height > 0 ? m.height : line_height_, l.height);
    return;
  }
  *x = cells_x(l, unit);
  *y = (line_height_ - natural_height()) / 2;  // the text's own place in a spaced row, as the hit test gives it
  *h = std::min(natural_height(), l.height);
}

uint32_t TextView::unit_at_xy(const Layout& l, float x, float y) const {
  if (hit_ok_) {
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (SUCCEEDED(l.layout->HitTestPoint(x, y, &trailing, &inside, &m))) return m.textPosition + (trailing ? m.length : 0);
  }
  const auto n = static_cast<uint32_t>(l.text.text.size());
  uint32_t best = 0;
  for (uint32_t u = 0; u <= n; ++u) {  // nearest unit boundary on the grid, not inside a surrogate pair
    if (u < n && l.text.text[u] >= 0xDC00 && l.text.text[u] <= 0xDFFF) continue;
    if (std::abs(cells_x(l, u) - x) < std::abs(cells_x(l, best) - x)) best = u;
    if (cells_x(l, u) > x + char_width_ * 2) break;
  }
  return best;
}

uint64_t TextView::offset_in_row(Layout& l, float x, float y) {
  const uint32_t unit = unit_at_xy(l, x, y);
  const uint64_t offset = offset_at(l, unit);
  const auto tops = row_tops(l);
  const auto starts = row_starts(l);
  size_t row = 0;
  while (row + 1 < tops.size() && tops[row + 1] <= y) ++row;
  row_end_.reset();
  if (hit_ok_ && row + 1 < starts.size() && unit == starts[row + 1]) row_end_ = offset;
  return offset;
}

void TextView::caret_pos(const Layout& l, uint64_t offset, float* x, float* y, float* h) const {
  const uint32_t unit = unit_at(l, offset);
  DWRITE_HIT_TEST_METRICS m{};
  if (!hit_ok_ || row_end_ != offset || !unit || FAILED(l.layout->HitTestTextPosition(unit - 1, TRUE, x, y, &m)))
    return pos_of(l, unit, x, y, h);
  *x = std::min(*x, l.layout->GetMaxWidth());  // spaces at the end hang over the edge
  *h = std::min(m.height > 0 ? m.height : line_height_, l.height);
}

void TextView::fill_units(const Layout& l, float ly, uint32_t us, uint32_t ue, ID2D1Brush* brush) {
  UINT32 n = 0;
  if (hit_ok_) l.layout->HitTestTextRange(us, ue - us, text_x(), ly, nullptr, 0, &n);
  std::vector<DWRITE_HIT_TEST_METRICS> hm(n);
  if (n && SUCCEEDED(l.layout->HitTestTextRange(us, ue - us, text_x(), ly, hm.data(), n, &n))) {
    for (const auto& r : hm) rt_->FillRectangle(D2D1::RectF(r.left, r.top, r.left + r.width, r.top + r.height), brush);
  } else {
    rt_->FillRectangle(D2D1::RectF(text_x() + cells_x(l, us), ly, text_x() + cells_x(l, ue), ly + line_height_), brush);
  }
}

void TextView::draw_code_back(const Layout& l, float ly) {
  for (const auto& run : md::runs_in(runs_, static_cast<uint32_t>(l.start), static_cast<uint32_t>(l.shown_end))) {
    if (run.kind != md::Kind::Code && run.kind != md::Kind::CodeLine) continue;
    const uint32_t us = unit_at(l, run.begin), ue = unit_at(l, std::min<uint64_t>(run.end, l.shown_end));
    if (ue <= us) continue;
    fill_units(l, ly, us, ue, code_back_brush_.p);
    backs_.push_back({run.begin, run.end});
  }
}

void TextView::paint() {
  if (!ed_ || !create_device()) return;
  const TextBuffer& b = ed_->buffer();
  const float area_h = area_height();
  rt_->BeginDraw();
  rt_->Clear(dark_ ? kDark.back : kLight.back);
  visible_.clear();
  visible_y_.clear();
  drawn_.clear();
  backs_.clear();
  drawn_numbers_.clear();
  painted_left_ = text_left();
  const bool numbered = number_columns() > 0, clipped = shift() > 0;
  const auto text_box = D2D1::RectF(text_left() - 1, 0, window_width(), area_h);  // moved text stays off the numbers
  const uint64_t sel_s = ed_->sel_start(), sel_e = ed_->sel_end(), caret = ed_->caret(), caret_line = ed_->caret_line();
  const uint64_t lines = b.line_count();
  if (top_line_ >= lines) top_line_ = lines - 1, top_row_ = 0;
  float y = 0;
  for (uint64_t line = top_line_; line < lines && y < area_h; ++line) {
    Layout l;
    if (!make_layout(line, &l, line == caret_line ? caret : 0)) break;  // joined emoji have many bytes per column
    float ly = y;
    if (line == top_line_) {
      const auto tops = row_tops(l);
      if (top_row_ >= tops.size()) top_row_ = static_cast<uint32_t>(tops.size() - 1);
      ly -= tops[top_row_];
    }
    if (clipped) rt_->PushAxisAlignedClip(text_box, D2D1_ANTIALIAS_MODE_ALIASED);
    if (!reading_ && !runs_.empty()) draw_code_back(l, ly);
    // Selection inside this line (and a marker for a selected line break).
    if (sel_s < sel_e && sel_s <= l.shown_end && sel_e > l.start) {
      const uint32_t us = unit_at(l, std::max(sel_s, l.start));
      const uint32_t ue = unit_at(l, std::min(sel_e, l.shown_end));
      if (ue > us) {
        fill_units(l, ly, us, ue, sel_brush_.p);
      }
      if (sel_e > l.shown_end && !l.truncated) {  // the line break is selected
        float x = 0, cy = 0, hh = 0;
        pos_of(l, static_cast<uint32_t>(l.text.text.size()), &x, &cy, &hh);
        const auto edges = row_edges(l);  // the whole row, so that spaced rows show no gaps
        rt_->FillRectangle(D2D1::RectF(text_x() + x, ly + edges[edges.size() - 2], text_x() + x + char_width_ / 2, ly + edges.back()), sel_brush_.p);
      }
    }
    rt_->DrawTextLayout(D2D1::Point2F(text_x(), ly), l.layout.p, text_brush_.p);
    if (clipped) rt_->PopAxisAlignedClip();
    if (numbered) draw_number(line, ly + std::max(0.0f, first_baseline(l) - baseline_), line == caret_line);
    if (!figures_.empty()) draw_figure(l, ly);
    if (caret >= l.start && caret <= l.shown_end && line == caret_line) {
      float x = 0, cy = 0, h = 0;
      caret_pos(l, caret, &x, &cy, &h);
      if (x >= shift()) rt_->FillRectangle(D2D1::RectF(text_x() + x, ly + cy, text_x() + x + 1.5f, ly + cy + h), caret_brush_.p);
    }
    y = ly + l.height;
    visible_y_.push_back(ly);
    visible_.push_back(std::move(l));
  }
  draw_status();
  if (rt_->EndDraw() == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
    discard_device();
    ::InvalidateRect(hwnd_, nullptr, FALSE);  // paint again with a new device
  }
}

float TextView::status_text_width(const std::wstring& text) {
  if (text.empty()) return 0;
  Com<IDWriteTextLayout> l;
  DWRITE_TEXT_METRICS m{};
  if (status_format_ && SUCCEEDED(dw_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), status_format_.p,
                                                        1.0e6f, kStatusHeight, l.put())) &&
      SUCCEEDED(l->GetMetrics(&m)) && m.widthIncludingTrailingWhitespace > 0)
    return std::ceil(m.widthIncludingTrailingWhitespace);
  return 12.0f * static_cast<float>(text.size());  // no metrics: assume full-width characters at 12 DIP
}

TextView::Status TextView::status() {
  const float w = static_cast<float>(width_px_) * 96.0f / static_cast<float>(dpi_);
  const float h = static_cast<float>(height_px_) * 96.0f / static_cast<float>(dpi_);
  const float top = h - kStatusHeight;
  Status s;
  s.bar = D2D1::RectF(0, top, w, h);
  s.left = badge_;
  const float lw = status_text_width(s.left);
  s.left_rect = D2D1::RectF(kStatusPad, top, kStatusPad + lw, h);
  std::wstring candidates[2];
  if (reading_) {
    candidates[0] = L"统计";
  } else {
    const TextBuffer& b = ed_->buffer();
    const uint64_t line = ed_->caret_line();
    candidates[1] = L"行 " + std::to_wstring(line + 1);
    // Column counting scans the line; skip it on huge lines.
    const auto ls = b.line_start(line);
    const bool col = ls && ed_->caret() - *ls <= (1u << 20);
    candidates[0] = candidates[1] + L"，列 " + (col ? std::to_wstring(ed_->caret_column() + 1) : std::wstring(L"—"));
  }
  s.right_rect = D2D1::RectF(w - kStatusPad, top, w - kStatusPad, h);
  for (const auto& c : candidates) {
    if (c.empty()) continue;
    const float rw = status_text_width(c);
    if (kStatusPad + lw + kStatusGap + rw + kStatusPad <= w) {
      s.right = c;
      s.right_rect = D2D1::RectF(w - kStatusPad - rw, top, w - kStatusPad, h);
      break;
    }
  }
  return s;
}

void TextView::set_badge(std::wstring badge) {
  if (badge == badge_) return;
  badge_ = std::move(badge);
  if (hwnd_) ::InvalidateRect(hwnd_, nullptr, FALSE);
}

TextView::StatusPart TextView::status_at(int x, int y) const {
  const float dx = static_cast<float>(x) * 96.0f / static_cast<float>(dpi_);
  const float dy = static_cast<float>(y) * 96.0f / static_cast<float>(dpi_);
  const Status& s = drawn_status_;
  if (s.bar.bottom <= s.bar.top || dy < s.bar.top) return StatusPart::None;
  constexpr float slack = 4.0f;  // a little room around the text for the pointer
  if (dx >= s.left_rect.left - slack && dx < s.left_rect.right + slack) return StatusPart::Badge;
  if (!s.right.empty() && dx >= s.right_rect.left - slack && dx < s.right_rect.right + slack) return StatusPart::Position;
  return StatusPart::Bar;
}

POINT TextView::status_point_px(StatusPart part) const {
  const Status& s = drawn_status_;
  D2D1_RECT_F gap = D2D1::RectF(s.left_rect.right + 8, s.bar.top, s.right_rect.left - 8, s.bar.bottom);
  const D2D1_RECT_F* r = part == StatusPart::Badge                          ? &s.left_rect
                         : part == StatusPart::Position && !s.right.empty() ? &s.right_rect
                         : part == StatusPart::Bar && gap.right > gap.left   ? &gap
                                                                             : nullptr;
  if (!r || s.bar.bottom <= s.bar.top) return {-1, -1};
  const float k = static_cast<float>(dpi_) / 96.0f;
  return {static_cast<LONG>((r->left + r->right) / 2 * k), static_cast<LONG>((r->top + r->bottom) / 2 * k)};
}

void TextView::draw_status() {
  const Status s = status();
  rt_->FillRectangle(s.bar, status_brush_.p);
  rt_->DrawText(s.left.c_str(), static_cast<UINT32>(s.left.size()), status_format_.p, s.left_rect, status_text_brush_.p);
  if (!s.right.empty())
    rt_->DrawText(s.right.c_str(), static_cast<UINT32>(s.right.size()), status_format_.p, s.right_rect,
                  status_text_brush_.p);
  last_status_ = s.left + L"    " + s.right;
  drawn_status_ = s;
}

void TextView::scroll_rows(int64_t rows) {
  const uint64_t lines = ed_->buffer().line_count();
  while (rows > 0) {
    Layout l;
    if (!make_layout(top_line_, &l)) break;
    if (top_row_ + 1 < row_tops(l).size()) ++top_row_;
    else if (top_line_ + 1 < lines) ++top_line_, top_row_ = 0;
    else break;
    --rows;
  }
  while (rows < 0) {
    if (top_row_ > 0) {
      --top_row_;
    } else if (top_line_ > 0) {
      --top_line_;
      Layout l;
      top_row_ = make_layout(top_line_, &l) ? static_cast<uint32_t>(row_tops(l).size() - 1) : 0;
    } else {
      break;
    }
    ++rows;
  }
  visible_.clear();
}

void TextView::scroll_to_line(uint64_t line, uint32_t row) {
  top_line_ = std::min(line, ed_->buffer().line_count() - 1);
  top_row_ = row;
  visible_.clear();
}

void TextView::fill_page() {
  const uint64_t line = top_line_;
  const uint32_t row = top_row_;
  top_line_ = ed_->buffer().line_count() - 1;
  Layout l;
  top_row_ = make_layout(top_line_, &l) ? static_cast<uint32_t>(row_tops(l).size() - 1) : 0;
  scroll_rows(1 - rows_that_fit(true));
  if (line < top_line_ || (line == top_line_ && row < top_row_)) top_line_ = line, top_row_ = row;
  visible_.clear();
}

int TextView::side_of(uint64_t offset, uint32_t* at_row) {
  const uint64_t at = *ed_->buffer().line_of(offset);
  Layout l;
  if (!make_layout(at, &l)) return 0;
  float x = 0, cy = 0, hh = 0;
  caret_pos(l, offset, &x, &cy, &hh);
  const auto own = row_edges(l);
  uint32_t row = 0;
  while (row + 2 < own.size() && own[row + 1] <= cy + 0.5f) ++row;
  if (at_row) *at_row = row;
  // A place stored while wrapping may name a row the line no longer has: paint() shows the last one then.
  if (at < top_line_ || (at == top_line_ && row < std::min<size_t>(top_row_, own.size() - 2))) return -1;
  // Rows differ in height: a line of Chinese text in a Latin font, a heading.
  const float area = area_height();
  float y = 0;
  for (uint64_t line = top_line_; line <= at && y < area; ++line) {
    Layout t;
    if (line != at && !make_layout(line, &t)) return 0;
    const auto edges = line == at ? own : row_edges(t);
    if (line == top_line_) y -= edges[std::min<size_t>(top_row_, edges.size() - 2)];
    if (line == at && y + edges[row + 1] <= area + 0.01f) return 0;
    y += edges.back();
  }
  return 1;
}

void TextView::ensure_caret_visible() {
  uint32_t row = 0;
  if (const int side = side_of(ed_->caret(), &row)) {
    top_line_ = ed_->caret_line();
    top_row_ = row;
    visible_.clear();
    if (side > 0) scroll_rows(1 - rows_that_fit(true));
  }
  follow_caret();
}

void TextView::show_caret_sideways() {
  if (!side_of(ed_->caret())) follow_caret();
}

void TextView::follow_caret() {
  Layout l;
  if (wraps() || !make_layout(ed_->caret_line(), &l, ed_->caret())) return;
  float x = 0, cy = 0, h = 0;
  pos_of(l, unit_at(l, ed_->caret()), &x, &cy, &h);
  const float wide = layout_width(), room = std::min(10 * char_width_, wide / 4);
  if (x >= shift_ && x <= shift_ + wide) return;
  shift_ = std::max(0.0f, x < shift_ ? x - room : x - wide + room);
  visible_.clear();
}

void TextView::scroll_columns(int columns) {
  if (wraps()) return;
  if (visible_.empty()) paint();
  const float most = std::max(shift_, max_visible_layout_width() + char_width_ - layout_width());  // never back
  shift_ = std::clamp(shift_ + static_cast<float>(columns) * char_width_, 0.0f, std::max(0.0f, most));
}

std::vector<float> TextView::row_edges(Layout& l) {
  auto edges = row_tops(l);
  edges.push_back(l.height);
  return edges;
}

int TextView::rows_that_fit(bool up) {
  const float area = area_height() + 0.01f;
  const uint64_t lines = ed_->buffer().line_count();
  float y = 0;
  int rows = 0;
  for (uint64_t line = top_line_; line < lines; up ? --line : ++line) {  // below 0 it wraps round, which ends it too
    Layout l;
    if (!make_layout(line, &l)) break;
    const auto edges = row_edges(l);
    const size_t count = edges.size() - 1, top = std::min<size_t>(top_row_, count - 1);
    const size_t skip = line != top_line_ ? 0 : up ? count - 1 - top : top;
    for (size_t i = skip; i < count; ++i) {
      const size_t at = up ? count - 1 - i : i;
      y += edges[at + 1] - edges[at];
      if (y > area) return std::max(rows, 1);
      ++rows;
    }
  }
  return std::max(1, rows + static_cast<int>((area - y) / line_height_));  // as if the document went on
}

uint64_t TextView::offset_at_point(int x_px, int y_px) {
  if (visible_.empty()) paint();
  if (visible_.empty()) return 0;
  float x = static_cast<float>(x_px) * 96.0f / static_cast<float>(dpi_);
  if (!wraps()) x = std::clamp(x, text_left(), text_left() + layout_width());  // not on text that is out of view
  const float y = static_cast<float>(y_px) * 96.0f / static_cast<float>(dpi_);
  size_t i = 0;
  while (i + 1 < visible_.size() && y >= visible_y_[i] + visible_[i].height) ++i;
  Layout& l = visible_[i];
  return offset_in_row(l, x - text_x(), std::max(0.0f, y - visible_y_[i]));
}

std::optional<uint64_t> TextView::char_at_point(int x_px, int y_px) {
  if (visible_.empty()) paint();
  if (visible_.empty()) return std::nullopt;
  const float x = static_cast<float>(x_px) * 96.0f / static_cast<float>(dpi_) - text_x();
  const float y = static_cast<float>(y_px) * 96.0f / static_cast<float>(dpi_);
  size_t i = 0;
  while (i + 1 < visible_.size() && y >= visible_y_[i] + visible_[i].height) ++i;
  const Layout& l = visible_[i];
  if (x < shift() || y < visible_y_[i] || y >= visible_y_[i] + l.height) return std::nullopt;
  const auto n = static_cast<uint32_t>(l.text.text.size());
  if (hit_ok_) {
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (FAILED(l.layout->HitTestPoint(x, y - visible_y_[i], &trailing, &inside, &m)) || !inside || m.textPosition >= n)
      return std::nullopt;
    return offset_at(l, m.textPosition);
  }
  for (uint32_t u = 0; u < n;) {  // the grid cell that holds x; a surrogate pair is one cell
    const uint32_t next = u + (l.text.text[u] >= 0xD800 && l.text.text[u] <= 0xDBFF && u + 1 < n ? 2 : 1);
    if (x < cells_x(l, u)) break;
    if (x < cells_x(l, next)) return offset_at(l, u);
    u = next;
  }
  return std::nullopt;
}

POINT TextView::caret_point_px() {
  for (size_t i = 0; i < visible_.size(); ++i) {
    Layout& l = visible_[i];
    if (ed_->caret() < l.start || ed_->caret_line() != l.line) continue;  // past shown_end: where the drawn part ends
    float x = 0, cy = 0, hh = 0;
    caret_pos(l, ed_->caret(), &x, &cy, &hh);
    const float k = static_cast<float>(dpi_) / 96.0f;
    x = std::max(text_left(), std::min(text_x() + x, window_width() - kMargin));  // it may be right of the window
    return POINT{static_cast<LONG>(x * k), static_cast<LONG>((visible_y_[i] + cy) * k)};
  }
  return POINT{0, 0};
}

uint64_t TextView::offset_rows_away(uint64_t offset, int rows) {
  const TextBuffer& b = ed_->buffer();
  uint64_t line = *b.line_of(offset);
  Layout l;
  if (!make_layout(line, &l)) return offset;
  float x = 0, cy = 0, hh = 0;
  caret_pos(l, offset, &x, &cy, &hh);
  if (!preferred_x_valid_) {
    preferred_x_ = x;
    preferred_x_valid_ = true;
  }
  auto tops = row_tops(l);
  int64_t row = 0;
  while (row + 1 < static_cast<int64_t>(tops.size()) && tops[row + 1] <= cy + 0.5f) ++row;
  row += rows;
  while (row < 0) {
    if (line == 0) return 0;
    --line;
    if (!make_layout(line, &l)) return offset;
    tops = row_tops(l);
    row += static_cast<int64_t>(tops.size());
  }
  while (row >= static_cast<int64_t>(tops.size())) {
    if (line + 1 >= b.line_count()) return b.size();
    row -= static_cast<int64_t>(tops.size());
    ++line;
    if (!make_layout(line, &l)) return offset;
    tops = row_tops(l);
  }
  return offset_in_row(l, preferred_x_, tops[row] + 1.0f);
}

}  // namespace markdow::app
