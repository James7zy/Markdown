#include <random>
#include <string>

#include "buffer/byte_source.hpp"
#include "markdown/reading.hpp"
#include "test.hpp"

using namespace markdow;
using namespace markdow::md;

namespace {
const std::atomic_bool running{false};

const char* name(Kind kind) {
  switch (kind) {
    case Kind::Heading: return "H";
    case Kind::Quote: return "Q";
    case Kind::Strong: return "B";
    case Kind::Emphasis: return "I";
    case Kind::Strike: return "S";
    case Kind::Code: return "C";
    case Kind::CodeLine: return "L";
    case Kind::Link: return "A";
    case Kind::Image: return "P";
    case Kind::Rule: return "R";
    case Kind::Header: return "T";
    case Kind::Mark: return "m";
    default: return "?";
  }
}

// Every run as kind{text}, in order; a heading's level follows its H.
std::string show(std::string_view text) {
  const auto doc = parse(*memory_source(std::string(text)), running);
  if (!doc) return "parse failed";
  const auto runs = source_runs(doc.document, running);
  if (!runs) return "runs failed";
  std::string out;
  for (const auto& r : *runs) {
    if (!out.empty()) out += ' ';
    out += name(r.kind);
    if (r.value) out += std::to_string(r.value);
    out += '{' + std::string(text.substr(r.begin, r.end - r.begin)) + '}';
  }
  return out;
}
}  // namespace

TEST(source_runs_headings_keep_their_line_and_mark_the_hashes) {
  CHECK_EQ(show("# 题"), "H1{# 题} m{#}");
  CHECK_EQ(show("### a b ##  "), "H3{### a b ##  } m{###} m{##}");
  CHECK_EQ(show("#"), "H1{#} m{#}");
  CHECK_EQ(show("甲\n乙\n==="), "H1{甲} H1{乙} H1{===} m{===}");
  CHECK_EQ(show("#\t题\t##\t"), "H1{#\t题\t##\t} m{#} m{##}");
  CHECK_EQ(show("#x"), "");
}

TEST(source_runs_inline_styles_include_their_delimiters) {
  CHECK_EQ(show("a **粗** b"), "B{**粗**} m{**} m{**}");
  CHECK_EQ(show("_斜_ ~~删~~"), "I{_斜_} m{_} m{_} S{~~删~~} m{~~} m{~~}");
  CHECK_EQ(show("**粗 *斜***"), "B{**粗 *斜***} m{**} I{*斜*} m{*} m{*} m{**}");
  CHECK_EQ(show("***x***"), "I{***x***} m{*} B{**x**} m{**} m{**} m{*}");
  CHECK_EQ(show("`码` `` a`b ``"), "C{`码`} m{`} m{`} C{`` a`b ``} m{``} m{``}");
  CHECK_EQ(show("a\\*b\\*"), "m{\\} m{\\}");
  CHECK_EQ(show("甲\\\n乙  \n丙"), "m{\\}");
  CHECK_EQ(show("2 * 3 ~x~ a_b_c"), "");
}

TEST(source_runs_links_style_the_label_and_mark_the_target) {
  CHECK_EQ(show("[链 *接*](u \"t\")"), "m{[} A{链 *接*} I{*接*} m{*} m{*} m{](u \"t\")}");
  CHECK_EQ(show("![图](p.png)[](x)"), "m{![} P{图} m{](p.png)} m{[} m{](x)}");
}

TEST(source_runs_lists_mark_bullets_numbers_and_boxes) {
  CHECK_EQ(show("- 甲\n  续\n+ 乙"), "m{-} m{+}");
  CHECK_EQ(show("12. a\n13. **b**"), "m{12.} m{13.} B{**b**} m{**} m{**}");
  CHECK_EQ(show("- [x] 完\n- [ ] 未"), "m{- [x]} m{- [ ]}");
}

TEST(source_runs_mark_every_level_of_a_quote) {
  CHECK_EQ(show("> 甲\n> 乙"), "Q{> 甲} m{>} Q{> 乙} m{>}");
  CHECK_EQ(show("> 甲\n>\n> > 乙\n>> 丙"),
           "Q{> 甲} m{>} Q{>} m{>} Q{> > 乙} m{>} Q{> 乙} m{>} Q{>> 丙} m{>} Q{> 丙} m{>}");
  CHECK_EQ(show("  > 甲\n  > 乙"), "Q{> 甲} m{>} Q{> 乙} m{>}");
  CHECK_EQ(show("- > 甲\n  > 乙"), "m{-} Q{> 甲} m{>} Q{> 乙} m{>}");
  CHECK_EQ(show("> - 甲\n>   - > 乙\n>     > 丙"),
           "Q{> - 甲} m{>} m{-} Q{>   - > 乙} m{>} m{-} Q{> 乙} m{>} Q{>     > 丙} m{>} Q{> 丙} m{>}");
  CHECK_EQ(show("> 甲\n> ---"), "Q{> 甲} m{>} H2{甲} Q{> ---} m{>} H2{---} m{---}");
}

TEST(source_runs_code_marks_only_the_fences) {
  CHECK_EQ(show("```cpp\n# a\n\n*b*\n```\n*c*"),
           "m{```cpp} L{# a} L{*b*} m{```} I{*c*} m{*} m{*}");
  CHECK_EQ(show("```\n```"), "m{```} m{```}");
  CHECK_EQ(show("~~~\nx"), "m{~~~} L{x}");
  CHECK_EQ(show("```"), "m{```}");
  CHECK_EQ(show("    # a\n\n    > b"), "L{    # a} L{    > b}");
  CHECK_EQ(show("> ```\n> > x\n> ```"),
           "Q{> ```} m{>} m{```} Q{> > x} m{>} L{> x} Q{> ```} m{>} m{```}");
}

TEST(source_runs_tables_mark_bars_and_the_delimiter_row) {
  CHECK_EQ(show("|甲|b|\n|-|:-:|\n|1|\n|1|2|3|"),
           "T{|甲|b|} m{|} m{|} m{|} m{|-|:-:|} m{|} m{|} m{|} m{|} m{|3|}");
  CHECK_EQ(show("|a|\n|-|"), "T{|a|} m{|} m{|} m{|-|}");
  CHECK_EQ(show("> a|b\n> -|-\n> *1*|2"),
           "Q{> a|b} m{>} T{a|b} m{|} Q{> -|-} m{>} m{-|-} Q{> *1*|2} m{>} I{*1*} m{*} m{*} m{|}");
}

TEST(source_runs_rules_and_line_endings) {
  CHECK_EQ(show("甲\n\n * * * \n"), "R{* * *}");
  CHECK_EQ(show("\xEF\xBB\xBF# a\r\n> b\r\n> c\r\n```\r\nx\r\n```\r\n"),
           "H1{# a} m{#} Q{> b} m{>} Q{> c} m{>} m{```} L{x} m{```}");
  CHECK_EQ(show("> a\r> b"), "Q{> a} m{>} Q{> b} m{>}");
  CHECK_EQ(show(""), "");
}

TEST(source_runs_offsets_are_document_bytes) {
  const auto doc = parse(*memory_source("\xEF\xBB\xBF# 题\r\n**b**"), running);
  CHECK(doc);
  const auto runs = source_runs(doc.document, running);
  CHECK(runs && *runs == (std::vector<StyleRun>{{3, 8, Kind::Heading, 1}, {3, 4, Kind::Mark}, {10, 15, Kind::Strong},
                                                 {10, 12, Kind::Mark}, {13, 15, Kind::Mark}}));
}

TEST(source_runs_limit_and_cancel_are_atomic) {
  const auto doc = parse(*memory_source("> **a**\n> b"), running);  // Q m B m m Q m
  CHECK(doc);
  CHECK(source_runs(doc.document, running, 7));
  CHECK(source_runs(doc.document, running, 6) == std::unexpected(Error::Limit));
  CHECK(source_runs(doc.document, std::atomic_bool{true}) == std::unexpected(Error::Cancelled));
}

TEST(source_runs_random_text_keeps_the_invariants) {
  static constexpr std::string_view kParts[] = {"> ", ">", "- ", "1. ", "# ", "```", "~~~", "**", "*", "_", "~~", "`",
                                                "[", "](u)", "![", "|", "|-|-|", "---", "===", "\\", "    ", "  ", " ",
                                                "\n", "\n", "\r\n", "\r", "甲", "😀", "a", "[x] "};
  std::mt19937 rng(74);
  size_t total = 0;
  for (int round = 0; round < 5000; ++round) {
    std::string text;
    for (int n = static_cast<int>(rng() % 40); n > 0; --n) text += kParts[rng() % std::size(kParts)];
    const auto doc = parse(*memory_source(std::string(text)), running);
    if (!doc) continue;
    const auto runs = source_runs(doc.document, running);
    CHECK(runs);
    if (!runs) continue;
    total += runs->size();
    uint32_t last = 0;
    bool ok = true;
    for (const auto& r : *runs) {
      ok = ok && r.begin >= last && r.begin < r.end && r.end <= text.size();
      if (!ok) break;
      last = r.begin;
      const auto part = text.substr(r.begin, r.end - r.begin);
      const auto inside = [&](size_t at) { return at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80; };
      ok = part.find_first_of("\r\n") == std::string::npos && !inside(r.begin) && !inside(r.end);
      if (r.kind == Kind::Mark) ok = ok && part.front() != ' ' && part.back() != ' ';
    }
    CHECK(ok);
  }
  CHECK(total > 10000);
}
