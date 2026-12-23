#include "markdown/reading.hpp"

#include "buffer/utf8.hpp"
#include "test.hpp"

using namespace markdow;
using namespace markdow::md;
namespace {
const std::atomic_bool running{false};
const std::string kRule = [] {
  std::string s;
  for (int i = 0; i < 16; ++i) s += "─";
  return s;
}();

bool nested(const Reading& r, size_t i, size_t end, Span parent) {
  while (i < end) {
    const auto span = r.visible[i];
    const auto next = r.source.nodes[i].next;
    if (span.begin < parent.begin || span.end < span.begin || span.end > parent.end ||
        !is_char_boundary(r.text, span.begin) || !is_char_boundary(r.text, span.end) ||
        next <= i || next > end || !nested(r, i + 1, next, span))
      return false;
    parent.begin = span.end;
    i = next;
  }
  return true;
}

void check(std::string input, std::string_view text,
           std::initializer_list<std::pair<Kind, std::string_view>> samples = {}) {
  const auto result = make_reading(*memory_source(input), running);
  CHECK(result);
  if (!result) return;
  const auto& r = *result;
  CHECK_EQ(r.source.bytes, input);
  CHECK_EQ(r.text, text);
  CHECK_EQ(r.visible.size(), r.source.nodes.size());
  if (r.visible.size() != r.source.nodes.size()) return;
  CHECK(nested(r, 0, r.visible.size(), {0, static_cast<uint32_t>(text.size())}));
  size_t i = 0;
  for (const auto& [kind, expected] : samples) {
    while (i < r.visible.size() && r.source.nodes[i].kind != kind) ++i;
    CHECK(i < r.visible.size());
    if (i == r.visible.size()) return;
    const auto span = r.visible[i++];
    CHECK_EQ(std::string_view(r.text).substr(span.begin, span.end - span.begin), expected);
  }
}
}  // namespace

TEST(reading_visible_ranges_cover_nested_and_repeated_styles) {
  check("", "");
  check("\xef\xbb\xbf# 猫🙂\r\n# 猫🙂\r\n\r\n> **粗 *斜* 体** ~~旧~~\r\n> 换  \r\n> 行",
        "猫🙂\n\n猫🙂\n\n│ 粗 斜 体 旧 换\n│ 行",
        {{Kind::Heading, "猫🙂"}, {Kind::Heading, "猫🙂"}, {Kind::Quote, "│ 粗 斜 体 旧 换\n│ 行"},
         {Kind::Strong, "粗 斜 体"}, {Kind::Emphasis, "斜"}, {Kind::Strike, "旧"},
         {Kind::SoftBreak, " "}, {Kind::HardBreak, "\n│ "}});
  check("\\*星\\* `*码*` <b>文字</b>\n\n---\n\n```cpp\r\n# a\r\n\r\n  b\r\n```",
        "*星* *码* <b>文字</b>\n\n" + kRule + "\n\n# a\n\n  b",
        {{Kind::Code, "*码*"}, {Kind::Rule, kRule}, {Kind::CodeBlock, "# a\n\n  b"}});
}

TEST(reading_blocks_are_spaced_and_nested_lines_carry_prefixes) {
  check("> ```\n> x\n> y\n> ```\n>\n> 后", "│ x\n│ y\n│\n│ 后",
        {{Kind::Quote, "│ x\n│ y\n│\n│ 后"}, {Kind::CodeBlock, "x\n│ y"}, {Kind::Paragraph, "后"}});
  check("- 甲  \n  续\n- 乙", "• 甲\n  续\n• 乙", {{Kind::Item, "• 甲\n  续"}, {Kind::HardBreak, "\n  "}});
  check("- 甲\n\n  > 引\n- 乙", "• 甲\n  │ 引\n• 乙", {{Kind::Quote, "│ 引"}});
  check("1. 甲\n\n   段二\n2. 乙", "1. 甲\n   段二\n2. 乙", {{Kind::Paragraph, "甲"}, {Kind::Paragraph, "段二"}});
  // An empty code line keeps no trailing prefix space (gate-2 finding).
  check("> ```\n> a\n>\n> b\n> ```", "│ a\n│\n│ b", {{Kind::CodeBlock, "a\n│\n│ b"}});
  check("- x\n\n  ```\n  a\n\n  b\n  ```", "• x\n  a\n\n  b", {{Kind::CodeBlock, "a\n\n  b"}});
  check("> ```\n>\n> a\n> ```", "│\n│ a", {{Kind::Quote, "│\n│ a"}, {Kind::CodeBlock, "\n│ a"}});
  check("> p\n>\n> ```\n>\n> a\n> ```", "│ p\n│\n│\n│ a", {{Kind::CodeBlock, "\n│ a"}});
  check("- x\n\n  ```\n\n  a\n  ```", "• x\n\n  a", {{Kind::CodeBlock, "\n  a"}});
}

TEST(reading_list_markers_and_table_columns) {
  check("8. 一\n8. [x] 二\n   - 子\n   - [ ] 空\n9. 三", "8. 一\n9. ☑ 二\n     • 子\n     ☐ 空\n10. 三",
        {{Kind::Item, "8. 一"}, {Kind::Task, "9. ☑ 二\n     • 子\n     ☐ 空"}, {Kind::BulletList, "• 子\n     ☐ 空"}});
  // Columns are padded to their widest cell by alignment; the last column gets no trailing padding.
  check("|甲|乙|丙|\n|:-|:-:|-:|\n|*A*||B|\n|C|", "甲 | 乙 | 丙\n---+----+---\nA  |    |  B\nC  |    |   ",
        {{Kind::Header, "甲 | 乙 | 丙"}, {Kind::Row, "A  |    |  B"}, {Kind::Cell, "A"},
         {Kind::Cell, ""}, {Kind::Cell, "B"}, {Kind::Row, "C  |    |   "}});
  check("|a|长|\n|-:|-|\n|一🙂|x|", "   a | 长\n-----+---\n一🙂 | x",
        {{Kind::Table, "   a | 长\n-----+---\n一🙂 | x"}, {Kind::Header, "   a | 长"}, {Kind::Cell, "a"}});
  // Emoji outside the CJK blocks are two columns as well (gate-2 finding).
  check("|🚀|x|\n|-|-|\n|ab|y|", "🚀 | x\n---+--\nab | y");
  check("|✅|🫠|\n|-|-|\n|ab|cd|", "✅ | 🫠\n---+---\nab | cd");
}

TEST(reading_link_and_picture_keep_distinct_labels_and_targets) {
  check("[**去**](a.md) ![鱼](fish.png) ![](https://example.org/x) []()",
        "去 [鱼] [图片] ", {{Kind::Link, "去"}, {Kind::Strong, "去"}, {Kind::Image, "[鱼]"},
                          {Kind::Image, "[图片]"}, {Kind::Link, ""}});
  const auto r = make_reading(*memory_source("[同](a)[同](b)"), running);
  CHECK(r && r->visible.size() == 5);
  if (!r || r->visible.size() != 5) return;
  CHECK_EQ(r->visible[1], (Span{0, 3}));
  CHECK_EQ(r->visible[3], (Span{3, 6}));
  CHECK_EQ(r->source.text(r->source.nodes[3].target), "b");
}

TEST(reading_limits_cancel_and_invalid_text_are_atomic) {
  const auto input = memory_source("- 甲\n- 乙");
  CHECK(make_reading(*input, running, 15));
  CHECK(make_reading(*input, running, 14) == std::unexpected(Error::Limit));
  CHECK(make_reading(*memory_source(""), running, 0));
  CHECK(make_reading(*input, std::atomic_bool{true}) == std::unexpected(Error::Cancelled));
  CHECK(make_reading(*memory_source("\xff"), running) == std::unexpected(Error::InvalidText));
  CHECK(make_reading(*memory_source(std::string((8u << 20) + 1, 'x')), running) == std::unexpected(Error::Limit));
}

TEST(reading_style_runs_split_at_line_breaks_with_outer_first) {
  const auto r = make_reading(
      *memory_source("# 题\n\n> **粗 *斜***  \n> ~~删~~ `码` [链](u)\n\n```\na\nb\n```\n\n![图](p) []()"), running);
  CHECK(r);
  if (!r) return;
  CHECK_EQ(r->text, "题\n\n│ 粗 斜\n│ 删 码 链\n\na\nb\n\n[图] ");
  const auto runs = style_runs(*r, running);
  CHECK(runs);
  if (!runs) return;
  using K = Kind;
  const std::vector<StyleRun> expected{
      {0, 3, K::Heading, 1},  {5, 16, K::Quote},   {9, 16, K::Strong},    {13, 16, K::Emphasis},
      {17, 32, K::Quote},     {21, 24, K::Strike}, {25, 28, K::Code},     {29, 32, K::Link},
      {34, 35, K::CodeLine},  {36, 37, K::CodeLine}, {39, 44, K::Image}};
  CHECK(*runs == expected);
  const auto line = runs_in(*runs, 17, 32);
  CHECK(std::vector<StyleRun>(line.begin(), line.end()) ==
        std::vector<StyleRun>(expected.begin() + 4, expected.begin() + 8));
  CHECK(runs_in(*runs, 32, 34).empty());
  CHECK(runs_in(*runs, 0, 1).size() == 1);
  CHECK(style_runs(*r, running, 11));
  CHECK(style_runs(*r, running, 10) == std::unexpected(Error::Limit));
  CHECK(style_runs(*r, std::atomic_bool{true}) == std::unexpected(Error::Cancelled));
}

TEST(reading_style_runs_split_nested_quotes_per_line) {
  const auto r = make_reading(*memory_source("> 甲\n>\n> > 乙\n> > 丙\n\n## 二"), running);
  CHECK(r);
  if (!r) return;
  CHECK_EQ(r->text, "│ 甲\n│\n│ │ 乙 丙\n\n二");
  const auto runs = style_runs(*r, running);
  CHECK(runs && *runs == (std::vector<StyleRun>{{0, 7, Kind::Quote}, {8, 11, Kind::Quote}, {12, 27, Kind::Quote},
                                                 {16, 27, Kind::Quote}, {29, 32, Kind::Heading, 2}}));
  const auto empty = make_reading(*memory_source(""), running);
  CHECK(empty && style_runs(*empty, running, 0) && style_runs(*empty, running)->empty());
}

TEST(reading_style_runs_mark_tables_headers_and_rules) {
  const auto r = make_reading(*memory_source("|甲|\n|-|\n|乙|\n\n---"), running);
  CHECK(r);
  if (!r) return;
  CHECK_EQ(r->text, "甲\n--\n乙\n\n" + kRule);
  const auto runs = style_runs(*r, running);
  CHECK(runs && *runs == (std::vector<StyleRun>{{0, 3, Kind::Table}, {0, 3, Kind::Header}, {4, 6, Kind::Table},
                                                 {7, 10, Kind::Table}, {12, 60, Kind::Rule}}));
}

// Every table line is fixed-pitch from its start, so a quote or item prefix shifts all rows alike (gate-2 finding).
TEST(reading_style_runs_cover_the_prefix_of_every_table_line) {
  const auto r = make_reading(*memory_source("> |a|bb|\n> |-|-|\n> |1|2|"), running);
  CHECK(r);
  if (!r) return;
  CHECK_EQ(r->text, "│ a | bb\n│ --+---\n│ 1 | 2");
  const auto runs = style_runs(*r, running);
  CHECK(runs && *runs == (std::vector<StyleRun>{{0, 10, Kind::Quote}, {0, 10, Kind::Table}, {4, 10, Kind::Header},
                                                 {11, 21, Kind::Quote}, {11, 21, Kind::Table},
                                                 {22, 31, Kind::Quote}, {22, 31, Kind::Table}}));
}

namespace {
std::vector<uint32_t> nodes_of(const Reading& r, Kind kind) {
  std::vector<uint32_t> out;
  for (uint32_t i = 0; i < r.source.nodes.size(); ++i)
    if (r.source.nodes[i].kind == kind) out.push_back(i);
  return out;
}
}  // namespace

TEST(reading_link_at_finds_the_innermost_link_under_an_offset) {
  const auto r = make_reading(*memory_source("前[**粗**链](a)[乙](b) 后\n\n- [项](c)\n\n> [引](d)\n\n[]()"), running);
  CHECK(r);
  if (!r) return;
  CHECK_EQ(r->text, "前粗链乙 后\n\n• 项\n\n│ 引\n\n");
  const auto links = nodes_of(*r, Kind::Link);
  CHECK_EQ(links.size(), 5u);
  if (links.size() != 5) return;
  using O = std::optional<uint32_t>;
  CHECK(link_at(*r, 0) == O{});
  CHECK(link_at(*r, 3) == O{links[0]});
  CHECK(link_at(*r, 6) == O{links[0]});
  CHECK(link_at(*r, 8) == O{links[0]});
  CHECK(link_at(*r, 9) == O{links[1]});
  CHECK(link_at(*r, 11) == O{links[1]});
  CHECK(link_at(*r, 12) == O{});
  CHECK(link_at(*r, 21) == O{});
  CHECK(link_at(*r, 22) == O{links[2]});
  CHECK(link_at(*r, 31) == O{links[3]});
  CHECK(link_at(*r, 36) == O{});
  CHECK(link_at(*r, 1000) == O{});
  // A picture inside a link belongs to that link.
  const auto pic = make_reading(*memory_source("[![图](p)](u)"), running);
  CHECK(pic && link_at(*pic, 1) == O{nodes_of(*pic, Kind::Link).at(0)});
}

TEST(reading_heading_for_anchor_follows_github_slugs) {
  const auto r = make_reading(*memory_source("# Hello, World!\n\n## 你好，世界\n\n# Hello World\n\n### A_b-c  d\n\n"
                                             "# hello world\n\n# `代码` 与 **粗**\n\n正文"),
                              running);
  CHECK(r);
  if (!r) return;
  const auto h = nodes_of(*r, Kind::Heading);
  CHECK_EQ(h.size(), 6u);
  if (h.size() != 6) return;
  using O = std::optional<uint32_t>;
  CHECK(heading_for_anchor(*r, "hello-world") == O{h[0]});
  CHECK(heading_for_anchor(*r, "你好世界") == O{h[1]});
  CHECK(heading_for_anchor(*r, "hello-world-1") == O{h[2]});
  CHECK(heading_for_anchor(*r, "a_b-c--d") == O{h[3]});
  CHECK(heading_for_anchor(*r, "hello-world-2") == O{h[4]});
  CHECK(heading_for_anchor(*r, "代码-与-粗") == O{h[5]});
  CHECK(heading_for_anchor(*r, "Hello-World") == O{h[0]});
  CHECK(heading_for_anchor(*r, "hello-world-3") == O{});
  CHECK(heading_for_anchor(*r, "正文") == O{});
  CHECK(heading_for_anchor(*r, "") == O{});
}

TEST(reading_figure_rows_fit_twenty_dip_rows_up_to_640_wide) {
  CHECK_EQ(figure_rows({1, 1}), 1u);
  CHECK_EQ(figure_rows({2, 2}), 1u);
  CHECK_EQ(figure_rows({640, 20}), 1u);
  CHECK_EQ(figure_rows({640, 21}), 2u);
  CHECK_EQ(figure_rows({1280, 40}), 1u);
  CHECK_EQ(figure_rows({1280, 41}), 2u);
  CHECK_EQ(figure_rows({64, 48}), 3u);
  CHECK_EQ(figure_rows({10, 10000}), 24u);
  CHECK_EQ(figure_rows({8192, 1}), 1u);
}

TEST(reading_reserves_figure_rows_after_the_line_of_each_picture) {
  std::vector<uint32_t> asked;
  const FigureRows two = [&](const Document& doc, uint32_t node) {
    CHECK(doc.nodes.at(node).kind == Kind::Image);
    asked.push_back(node);
    return 2u;
  };
  const auto r = make_reading(*memory_source("前 ![a](a.png) 中 ![b](b.png)\n\n后"), running, 8u << 20, two);
  CHECK(r);
  if (!r) return;
  CHECK_EQ(r->text, "前 [a] 中 [b]\n\n\n\n\n\n后");
  const auto images = nodes_of(*r, Kind::Image);
  CHECK(asked == images);
  CHECK(r->figures == (std::vector<Figure>{{images.at(0), 16, 2}, {images.at(1), 18, 2}}));

  // Quote lines keep their bar; a hard break ends the picture's line; the document end flushes too.
  const FigureRows one = [](const Document&, uint32_t) { return 1u; };
  const auto q = make_reading(*memory_source("> ![q](q.png)\n>\n> 后"), running, 8u << 20, one);
  CHECK(q && q->text == "│ [q]\n│\n│\n│ 后");
  CHECK(q && q->figures == (std::vector<Figure>{{nodes_of(*q, Kind::Image).at(0), 8, 1}}));
  // A picture that ends a quote or an item reserves its rows before the container's prefix is gone.
  const auto last = make_reading(*memory_source("> ![q](q.png)\n\n后"), running, 8u << 20, one);
  CHECK(last && last->text == "│ [q]\n│\n\n后");
  const auto item = make_reading(*memory_source("- ![l](l.png)\n- b"), running, 8u << 20, one);
  CHECK(item && item->text == "• [l]\n\n• b" && item->figures.size() == 1 && item->figures[0].line == 8);
  const auto h = make_reading(*memory_source("![h](h.png)  \n续"), running, 8u << 20, one);
  CHECK(h && h->text == "[h]\n\n续" && h->figures.size() == 1 && h->figures[0].line == 4);
  const auto e = make_reading(*memory_source("![e](e.png)"), running, 8u << 20, one);
  CHECK(e && e->text == "[e]\n" && e->figures.size() == 1 && e->figures[0].line == 4);

  // A table cell never reserves rows; 0 reserves nothing.
  asked.clear();
  const auto t = make_reading(*memory_source("|![t](t.png)|\n|-|"), running, 8u << 20, two);
  CHECK(t && t->figures.empty() && asked.empty() && t->text == "[t]\n---");
  // A table before a picture does not stop its rows (gate-2 finding).
  const auto after = make_reading(*memory_source("|x|\n|-|\n\n![a](a.png)"), running, 8u << 20, one);
  CHECK(after && after->figures.size() == 1 && after->text.ends_with("\n\n[a]\n"));
  const FigureRows none = [](const Document&, uint32_t) { return 0u; };
  const auto z = make_reading(*memory_source("![a](a.png)"), running, 8u << 20, none);
  CHECK(z && z->text == "[a]" && z->figures.empty());
  const auto plain = make_reading(*memory_source("![a](a.png)"), running);
  CHECK(plain && plain->text == "[a]" && plain->figures.empty());
}

TEST(reading_figure_rows_count_against_the_limit_and_stop) {
  const FigureRows three = [](const Document&, uint32_t) { return 3u; };
  CHECK(make_reading(*memory_source("![a](a.png)"), running, 6, three));
  CHECK(make_reading(*memory_source("![a](a.png)"), running, 5, three) == std::unexpected(Error::Limit));
  std::atomic_bool stop{false};
  const FigureRows halt = [&](const Document&, uint32_t) {
    stop = true;
    return 1u;
  };
  CHECK(make_reading(*memory_source("![a](a.png)\n\n![b](b.png)"), stop, 8u << 20, halt) ==
        std::unexpected(Error::Cancelled));
}

namespace {
void check_outline(std::string input, const std::vector<OutlineItem>& expected) {
  const auto r = make_reading(*memory_source(input), running);
  CHECK(r);
  if (!r) return;
  const auto got = outline(*r);
  CHECK_EQ(got.size(), expected.size());
  if (got.size() != expected.size()) return;
  for (size_t i = 0; i < got.size(); ++i) {
    CHECK_EQ(got[i].title, expected[i].title);
    CHECK_EQ(got[i].level, expected[i].level);
    CHECK_EQ(got[i].source, expected[i].source);
    CHECK_EQ(got[i].visible, expected[i].visible);
  }
}
}  // namespace

TEST(reading_outline_lists_headings_in_order_with_both_positions) {
  check_outline("", {});
  check_outline("text\n\n```\n# code\n```\n", {});
  // Repeated and empty headings keep their own rows and places.
  check_outline("# A\n\n### A\n\n#\n\n# A", {{1, 0, 0, "A"}, {3, 5, 3, "A"}, {1, 12, 6, ""}, {1, 15, 8, "A"}});
}

TEST(reading_outline_titles_are_the_shown_text) {
  check_outline("## **b** `c` [l](u) ![i](p) \\*", {{2, 0, 0, "b c l [i] *"}});
  check_outline("p\n\n中\n文\n===\n", {{1, 3, 3, "中 文"}});
  // A hard break still gives one line, without the bars of the quote it stands in.
  check_outline("a  \nb\n---\n", {{2, 0, 0, "a b"}});
  check_outline("> a\\\n> b\n> ---\n", {{2, 2, 4, "a b"}});
}

TEST(reading_outline_titles_ignore_the_rows_kept_for_pictures) {
  const FigureRows three = [](const Document&, uint32_t) { return 3u; };
  const std::string input = "![a](p)\\\nb\n---\n";
  const auto plain = make_reading(*memory_source(input), running);
  const auto pictures = make_reading(*memory_source(input), running, 8u << 20, three);
  CHECK(plain && pictures);
  if (!plain || !pictures) return;
  CHECK(outline(*plain) == (std::vector<OutlineItem>{{2, 0, 0, "[a] b"}}));
  CHECK(outline(*pictures) == outline(*plain));
}

TEST(reading_outline_counts_bom_crlf_and_containers) {
  check_outline("\xEF\xBB\xBF# A\r\n\r\n## B\r\n", {{1, 3, 0, "A"}, {2, 10, 3, "B"}});
  check_outline("> # q\n\n- # i\n", {{1, 2, 4, "q"}, {1, 9, 11, "i"}});
}
