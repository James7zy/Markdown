// Source view (ADR-0005 §2): draws only the visible lines of an Editor with Direct2D/DirectWrite,
// soft-wraps them, and maps between pixels and byte offsets. Windows-only (L4).
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "editor/editor.hpp"
#include "editor/line_text.hpp"
#include "markdown/reading.hpp"

namespace markdow::app {

template <typename T>
struct Com {  // minimal owning COM pointer
  T* p = nullptr;
  Com() = default;
  Com(const Com&) = delete;
  Com& operator=(const Com&) = delete;
  Com(Com&& o) noexcept : p(o.p) { o.p = nullptr; }
  Com& operator=(Com&& o) noexcept {
    if (this != &o) {
      reset();
      p = o.p;
      o.p = nullptr;
    }
    return *this;
  }
  ~Com() { reset(); }
  void reset() {
    if (p) p->Release();
    p = nullptr;
  }
  T** put() {
    reset();
    return &p;
  }
  T* operator->() const { return p; }
  explicit operator bool() const { return p != nullptr; }
};

// Lines longer than this are shown truncated and never wrapped (ADR-0004 §4: > 1 MiB lines only render
// a window; the first release shows the first 64 KiB of such a line).
// Each byte decodes to at most one UTF-16 unit, so a layout stays far below 65535 units, where Wine's
// DirectWrite overflows a 16-bit cluster count and crashes (MKD-52 gate-2 B1).
inline constexpr uint64_t kMaxRenderedLineBytes = 32u << 10;

class TextView {
 public:
  bool init(HWND hwnd);
  void set_editor(Editor* e) { ed_ = e, runs_ = {}, shift_ = 0; }
  void resize(UINT width_px, UINT height_px);
  void set_dpi(UINT dpi);
  UINT dpi() const { return dpi_; }
  struct Palette {
    D2D1_COLOR_F back, text, selection, caret, bar, bar_text, code, link, dim, heading, quote, code_back;
  };
  void set_dark(bool dark);  // repaints when it changes
  Palette painted() const;   // self-test: the colours the brushes of the last paint hold
  void paint();
  void discard_device();

  // Scrolling (in visual rows) and viewport.
  void scroll_rows(int64_t rows);
  void scroll_to_line(uint64_t line, uint32_t row = 0);
  void fill_page();  // scrolls back if there is less than a page below the top
  uint32_t top_row() const { return top_row_; }
  void ensure_caret_visible();
  void scroll_columns(int columns);  // to the right, while rows do not wrap (MKD-52)
  void show_caret_sideways();  // if its row is in view
  void set_shift(float shift) { shift_ = shift; }  // as shift() gave it
  float shift() const { return wraps() ? 0 : shift_; }  // how far the text is moved to the left, in DIPs
  // Where the row of that offset is: 0 all on screen, -1 above, 1 below, if only in part.
  int side_of(uint64_t offset, uint32_t* row = nullptr);
  uint64_t top_line() const { return top_line_; }
  int page_rows() const;  // an estimate, for the scroll bar's proportions
  // Rows that fit whole into the text area at their real heights: from the top row on, or upwards with it as the last.
  int rows_that_fit(bool up);
  uint64_t last_whole_line() const;  // self-test: as painted

  // Pointer mapping. x, y are client pixels.
  uint64_t offset_at_point(int x, int y);
  // The end of a wrapped row and the start of the next are one offset. offset_at_point and offset_rows_away note here
  // when they mean the end; while the caret has that offset, it is drawn there. reset_preferred_x forgets it.
  std::optional<uint64_t> row_end() const { return row_end_; }
  void set_row_end(std::optional<uint64_t> offset) { row_end_ = offset; }
  // The start of the character drawn under the point, if any: unlike offset_at_point it never moves to the
  // nearest caret gap, so the right half of a character or the end of a wrapped row stays on that character.
  std::optional<uint64_t> char_at_point(int x, int y);
  POINT caret_point_px();  // top-left of the caret, client pixels (for the IME window)
  float natural_height_px() const { return natural_height() * dpi_ / 96.0f; }
  float line_height_px() const { return line_height_ * dpi_ / 96.0f; }

  // Visual-row caret movement (soft wrap aware); keeps the preferred x across calls.
  uint64_t offset_rows_away(uint64_t offset, int rows);
  void reset_preferred_x() { preferred_x_valid_ = false, row_end_.reset(); }

  void set_wrap(bool on);
  bool wrap() const { return wrap_; }
  // Line numbers beside the source (MKD-74c), on by default; never beside reading text. Hidden while the window has
  // less than 20 characters of room for the text.
  void set_line_numbers(bool on);
  bool line_numbers() const { return numbers_; }
  int number_columns() const;  // digits the column has room for; 0 when it is not shown
  struct Number {              // self-test: one painted number, in DIPs
    uint64_t line = 0;         // from 1
    bool current = false;      // the caret's line, drawn in the text colour
    float left = 0, right = 0, top = 0;
  };
  const std::vector<Number>& drawn_numbers() const { return drawn_numbers_; }
  std::optional<uint64_t> first_visible();  // the first character of the top row
  void wrap_anyway(bool on) { wrap_anyway_ = on; }  // self-test: wrap although Wine cannot hit test wrapped rows
  float text_left() const;  // where the text starts: the margin and the number column
  static constexpr float kMinFontSize = 6.0f, kMaxFontSize = 72.0f;
  bool zoom(int steps);  // steps of 1 DIP font size; 0 resets; false if no text format could be made
  bool set_font_size(float size);  // in DIPs; false and unchanged if no text format could be made
  float font_size() const { return font_size_; }
  bool set_line_spacing(int percent);  // of a row's natural height; false and unchanged if that failed
  int line_spacing() const { return spacing_; }
  void set_reading_width(int characters);  // the widest reading text, centred; 0: the whole window
  int reading_width() const { return reading_columns_; }
  float row_pitch() const { return visible_y_.size() > 1 ? visible_y_[1] - visible_y_[0] : 0; }  // self-test: as painted
  std::optional<float> top_of(uint64_t line) const;  // self-test: as painted
  std::vector<std::vector<float>> bars() const;  // self-test: x of every '|' and '+', for each painted line that has one
  float wrapped_pitch();  // self-test: the distance of the first two rows of the first painted line, 0 for one row
  float painted_left() const { return painted_left_; }  // self-test
  float text_width() const { return layout_width(); }  // self-test
  float char_width() const { return char_width_; }  // self-test
  // A family name, or "" for the default one. False and unchanged if it is not installed, or not of fixed pitch.
  bool set_source_font(const std::wstring& family);
  bool set_reading_font(const std::wstring& family);
  const std::wstring& source_font() const { return font_family_; }
  const std::wstring& reading_font() const { return prose_family_; }
  const std::wstring& default_font(bool source) const { return source ? default_family_ : default_prose_; }  // self-test
  std::wstring dialog_name(bool source) const;  // the current font as the system's font list names it
  std::wstring family_of(const LOGFONTW& font) const;  // "" if DirectWrite does not have it
  std::wstring drawn_family(uint64_t offset) const;  // self-test: in the last painted layouts
  float default_font_size() const { return default_font_size_; }
  // False where DirectWrite hit testing is unavailable (Wine 9 stubs it): positions are then estimated on a
  // monospace grid, soft wrap is off and vertical moves go by logical line.
  bool precise() const { return hit_ok_; }
  float max_visible_layout_width() const;  // self-test: widest line layout on screen, in DIPs

  // Reading mode (MKD-23): the shown editor holds reading text; runs are its per-line styles, borrowed
  // until set_source().
  void set_reading(std::span<const md::StyleRun> runs);
  void set_source();
  // Source mode (MKD-74): md::source_runs() of the shown editor, borrowed until the next call or set_editor(). The
  // caller asks for the repaint.
  void set_source_runs(std::span<const md::StyleRun> runs) { runs_ = runs; }
  bool shows(std::span<const md::StyleRun> runs) const {  // self-test: exactly these, not a span left behind
    return runs_.data() == runs.data() && runs_.size() == runs.size();
  }
  // Status bar (MKD-73a): the mode badge on the left, set by the window, and on the right the caret position
  // (source) or a stats entry (reading). The badge always stays whole; the right entry drops its column, then
  // itself, when the bar is too narrow, so the two never overlap.
  void set_badge(std::wstring badge);  // repaints when the badge changes
  enum class StatusPart { None, Bar, Badge, Position };
  struct Status {
    std::wstring left, right;
    D2D1_RECT_F bar{}, left_rect{}, right_rect{};  // DIPs; right_rect has no width when right is empty
  };
  Status status();                                    // the parts and rectangles the next paint draws
  const Status& drawn_status() const { return drawn_status_; }  // what the last paint drew
  // Hit testing goes by the last paint, so a click lands on what the user sees.
  StatusPart status_at(int x, int y) const;  // client pixels; None above the bar
  POINT status_point_px(StatusPart part) const;  // centre of a drawn entry (Bar: between them); x < 0 if none
  float status_text_width(const std::wstring& text);  // DIPs, as DirectWrite lays it out
  // Pictures drawn over the rows the reading text reserved for them; figures[k] shows pictures[k]. Both spans
  // must outlive the reading view.
  void set_figures(std::span<const md::Figure> figures, std::span<const md::Picture> pictures);
  // Self-test: the pictures the last paint drew, by their pixel size, and whether each stayed inside its rows
  // and the free width.
  struct Drawn {
    md::Extent size;
    bool fits;
    float width, height, bottom;  // in DIPs
    uint64_t next;  // the line below its rows
  };
  const std::vector<Drawn>& drawn_figures() const { return drawn_; }
  // Self-test: what DirectWrite holds for the character at offset in the last painted layouts.
  struct Format {
    bool found = false, bold = false, italic = false, strike = false, underline = false, mono = false,
         code = false, dim = false, large = false, link = false, heading = false,
         quote = false, back = false;  // mono: fixed-pitch family; code: mono with the code colour; back: painted behind
  };
  Format format_at(uint64_t offset) const;
  const std::wstring& last_status() const { return last_status_; }

 private:
  struct Layout {
    uint64_t line = 0;
    uint64_t start = 0;       // byte offset of the line start
    uint64_t shown_end = 0;   // byte offset where the shown text ends
    bool truncated = false;
    LineText text;
    Com<IDWriteTextLayout> layout;
    float height = 0;  // DIPs
  };
  bool create_device();
  bool make_layout(uint64_t line, Layout* out, uint64_t reach = 0);  // unwrapped, at least up to that offset
  float window_width() const { return static_cast<float>(width_px_) * 96.0f / static_cast<float>(dpi_); }
  float layout_width() const;
  float text_x() const { return text_left() - shift(); }  // of the start of a line, perhaps left of the window
  void follow_caret();
  float first_baseline(const Layout& l) const;
  std::vector<uint32_t> row_starts(const Layout& l);  // first unit of each visual row
  std::vector<float> row_tops(Layout& l);  // y of each visual row inside the layout
  std::vector<float> row_edges(Layout& l);  // ... and the bottom of the last
  uint32_t unit_at(const Layout& l, uint64_t offset) const;
  // Hit testing with the monospace fallback (see precise()). x, y are inside the layout, in DIPs.
  void pos_of(const Layout& l, uint32_t unit, float* x, float* y, float* h) const;
  uint32_t unit_at_xy(const Layout& l, float x, float y) const;
  uint64_t offset_in_row(Layout& l, float x, float y);  // sets row_end_
  void caret_pos(const Layout& l, uint64_t offset, float* x, float* y, float* h) const;  // minds row_end_
  void draw_figure(const Layout& l, float ly);
  void fill_units(const Layout& l, float ly, uint32_t us, uint32_t ue, ID2D1Brush* brush);
  bool wraps() const { return wrap_ && (hit_ok_ || wrap_anyway_); }
  bool narrowed() const { return reading_ && reading_columns_ && wraps(); }  // unwrapped, it would only hide text
  float area_height() const;  // of the text, above the status bar, in DIPs
  float natural_height() const { return line_height_ / (spaced_ ? static_cast<float>(spacing_) / 100.0f : 1.0f); }
  struct Place {
    size_t index;  // of the figure
    uint64_t first;  // line
    float x, w, h, row;  // from the text's left edge, in DIPs; the height of each of its rows
  };
  std::optional<Place> figure_at(const Layout& l);
  void keep_first(std::optional<uint64_t> first);  // after a change of the layout: that text in the top row again
  void draw_number(uint64_t line, float ly, bool current);
  void draw_code_back(const Layout& l, float ly);
  float cells_x(const Layout& l, uint32_t unit) const;
  uint64_t offset_at(const Layout& l, uint32_t unit) const;
  void apply_styles(Layout& l);
  void align_columns(Layout& l, DWRITE_TEXT_RANGE table);
  void draw_status();

  HWND hwnd_ = nullptr;
  Editor* ed_ = nullptr;
  Com<ID2D1Factory> d2d_;
  Com<IDWriteFactory> dw_;
  Com<ID2D1HwndRenderTarget> rt_;
  Com<ID2D1SolidColorBrush> text_brush_, sel_brush_, caret_brush_, status_brush_, status_text_brush_;
  Com<ID2D1SolidColorBrush> code_brush_, link_brush_, dim_brush_, heading_brush_, quote_brush_, code_back_brush_;
  std::vector<md::Span> backs_;  // self-test: the bytes the last paint put a code background behind
  std::span<const md::Figure> figures_;
  std::span<const md::Picture> pictures_;
  std::vector<Com<ID2D1Bitmap>> bitmaps_;  // made on first paint, per device
  std::vector<Drawn> drawn_;
  Com<IDWriteTextFormat> format_, status_format_, reading_format_;
  std::wstring font_family_, prose_family_, default_family_, default_prose_;
  bool reading_ = false;
  std::span<const md::StyleRun> runs_;
  std::wstring badge_ = L"源码", last_status_;
  Status drawn_status_;
  bool dark_ = false;
  UINT width_px_ = 0, height_px_ = 0, dpi_ = 96;
  float font_size_ = 15.0f, default_font_size_ = 15.0f, line_height_ = 20.0f, char_width_ = 8.0f, baseline_ = 0;
  bool wrap_ = true;
  bool numbers_ = true, wrap_anyway_ = false;
  float painted_left_ = 0;
  int spacing_ = 100, reading_columns_ = 0;
  bool spaced_ = false;  // the formats have that spacing
  std::vector<Number> drawn_numbers_;
  bool hit_ok_ = true;
  uint64_t top_line_ = 0;
  uint32_t top_row_ = 0;  // visual row inside top_line_
  float shift_ = 0;
  std::vector<Layout> visible_;  // from the last paint
  std::vector<float> visible_y_;
  float preferred_x_ = 0;
  bool preferred_x_valid_ = false;
  std::optional<uint64_t> row_end_;
  static constexpr float kMargin = 6.0f;
  static constexpr float kStatusHeight = 22.0f;
  static constexpr float kStatusPad = 10.0f, kStatusGap = 16.0f;
};

}  // namespace markdow::app
