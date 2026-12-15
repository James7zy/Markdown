#include "markdown/reading.hpp"

#include "buffer/utf8.hpp"
#include "test.hpp"

using namespace markdow;
using namespace markdow::md;
namespace {
const std::atomic_bool running{false};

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
        "猫🙂\n猫🙂\n粗 斜 体 旧 换\n行",
        {{Kind::Heading, "猫🙂"}, {Kind::Heading, "猫🙂"}, {Kind::Quote, "粗 斜 体 旧 换\n行"},
         {Kind::Strong, "粗 斜 体"}, {Kind::Emphasis, "斜"}, {Kind::Strike, "旧"},
         {Kind::SoftBreak, " "}, {Kind::HardBreak, "\n"}});
  check("\\*星\\* `*码*` <b>文字</b>\n\n---\n\n```cpp\r\n# a\r\n\r\n  b\r\n```",
        "*星* *码* <b>文字</b>\n───\n# a\n\n  b",
        {{Kind::Code, "*码*"}, {Kind::Rule, "───"}, {Kind::CodeBlock, "# a\n\n  b"}});
}

TEST(reading_list_markers_and_table_columns) {
  check("8. 一\n8. [x] 二\n   - 子\n   - [ ] 空\n9. 三", "8. 一\n9. ☑ 二\n• 子\n☐ 空\n10. 三",
        {{Kind::Item, "8. 一"}, {Kind::Task, "9. ☑ 二\n• 子\n☐ 空"}, {Kind::BulletList, "• 子\n☐ 空"}});
  check("|甲|乙|丙|\n|:-|:-:|-:|\n|*A*||B|\n|C|", "甲\t乙\t丙\nA\t\tB\nC\t\t",
        {{Kind::Header, "甲\t乙\t丙"}, {Kind::Row, "A\t\tB"}, {Kind::Cell, "A"},
         {Kind::Cell, ""}, {Kind::Cell, "B"}, {Kind::Row, "C\t\t"}});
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
