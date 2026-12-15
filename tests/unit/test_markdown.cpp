#include "markdown/parser.hpp"

#include <algorithm>
#include <new>
#include <random>

#include "test.hpp"

using namespace markdow;
using namespace markdow::md;
namespace {
using K = Kind;
const std::atomic_bool running{false};

Result read(std::string s, Limits limits = {}) {
  return parse(*memory_source(std::move(s)), running, limits);
}

bool valid(const Document& d, uint32_t first, uint32_t end, Span parent, unsigned depth = 0) {
  if (depth > 100) return false;
  uint32_t previous = parent.begin;
  for (auto i = first; i < end;) {
    const auto& n = d.nodes[i];
    const auto within = [&](Span s) {
      return s.begin >= n.source.begin && s.begin <= s.end && s.end <= n.source.end &&
             (s.begin == d.bytes.size() || (d.bytes[s.begin] & 0xc0) != 0x80) &&
             (s.end == d.bytes.size() || (d.bytes[s.end] & 0xc0) != 0x80);
    };
    if (n.source.begin < previous || n.source.end > parent.end || !within(n.source) || !within(n.content) ||
        (n.target != Span{} && !within(n.target)) || n.next <= i || n.next > end ||
        !valid(d, i + 1, n.next, n.source, depth + 1))
      return false;
    previous = n.source.end;
    i = n.next;
  }
  return true;
}

bool valid(const Document& d) {
  return valid(d, 0, d.nodes.size(), {0, static_cast<uint32_t>(d.bytes.size())});
}

// Selected examples from CommonMark 0.31.2 (John MacFarlane) and GFM 0.29-gfm,
// CC BY-SA 4.0. See docs/specs/mkd-54-parser.md for attribution and scope.
Document expect(std::string s, std::initializer_list<K> kinds,
                std::initializer_list<std::string_view> leaves = {}, Limits limits = {}) {
  auto r = read(s, limits);
  auto& d = r.document;
  CHECK(r && d.bytes == s && valid(d));
  if (d.nodes.size() != kinds.size() || !std::equal(kinds.begin(), kinds.end(), d.nodes.begin(),
                                                    [](K k, const Node& n) { return k == n.kind; })) {
    std::fprintf(stderr, "Unexpected tree for %.90s (%zu nodes)\n", s.c_str(), d.nodes.size());
    CHECK(false);
  }
  if (leaves.size()) {
    std::vector<std::string_view> actual;
    for (const auto& n : d.nodes)
      if (n.kind == K::Text || n.kind == K::CodeLine || n.kind == K::Code)
        actual.push_back(d.text(n.content));
    CHECK(std::equal(actual.begin(), actual.end(), leaves.begin(), leaves.end()));
  }
  return std::move(d);
}
void failed(const Result& r, Error error) {
  CHECK(r.error == error && r.document.nodes.empty() && r.document.bytes.empty());
}
}  // namespace

TEST(markdown_heading_rule_offsets) {
  expect("", {});
  expect("\xef\xbb\xbf\r\n  \n", {});
  expect("***\n---\n___\n", {K::Rule, K::Rule, K::Rule});
  expect(" - - -\n", {K::Rule});
  for (const auto* s : {"+++\n", "===\n", "####### foo\n", "#无空格", "-word", "1234567890. x"})
    expect(s, {K::Paragraph, K::Text});
  expect("# foo#\n", {K::Heading, K::Text}, {"foo#"});
  expect("Foo *bar*\n=========\n\nFoo *bar*\n---------\n",
         {K::Heading, K::Text, K::Emphasis, K::Text, K::Heading, K::Text, K::Emphasis, K::Text},
         {"Foo ", "bar", "Foo ", "bar"});
  expect("Foo\n-------------------------\n\nFoo\n=\n", {K::Heading, K::Text, K::Heading, K::Text});
  std::string atx;
  for (int i = 1; i <= 6; ++i) atx += std::string(i, '#') + " foo\n";
  const auto six = read(atx);
  CHECK(six && six.document.nodes.size() == 12);
  for (size_t i = 0; i < six.document.nodes.size(); i += 2) {
    CHECK_EQ(six.document.nodes[i].value, i / 2 + 1);
    CHECK_EQ(six.document.text(six.document.nodes[i].content), "foo");
  }
  const auto d =
      expect("\xef\xbb\xbf# 甲🙂 #\r\n# 甲🙂\r标题\n==",
             {K::Heading, K::Text, K::Heading, K::Text, K::Heading, K::Text}, {"甲🙂", "甲🙂", "标题"});
  if (d.nodes.size() != 6) return;
  CHECK_EQ(d.nodes[0].source, (Span{3, 14}));
  CHECK_EQ(d.nodes[0].content, (Span{5, 12}));
  CHECK_EQ(d.nodes[2].content, (Span{18, 25}));
  CHECK_EQ(d.nodes[4].source, (Span{26, 35}));
  CHECK_EQ(d.nodes[4].value, 1u);
}

TEST(markdown_paragraph_breaks_and_quotes) {
  expect("aaa\n\nbbb\n", {K::Paragraph, K::Text, K::Paragraph, K::Text}, {"aaa", "bbb"});
  expect("  aaa\n bbb\n", {K::Paragraph, K::Text, K::SoftBreak, K::Text}, {"aaa", "bbb"});
  for (const auto* s : {"foo  \nbaz\n", "foo\\\nbaz\n", "foo  \r\nbaz"})
    expect(s, {K::Paragraph, K::Text, K::HardBreak, K::Text}, {"foo", "baz"});
  expect("foo\nbaz\n", {K::Paragraph, K::Text, K::SoftBreak, K::Text});
  auto d = expect("> # Foo\n> bar\n> baz\n",
                  {K::Quote, K::Heading, K::Text, K::Paragraph, K::Text, K::SoftBreak, K::Text},
                  {"Foo", "bar", "baz"});
  if (!d.nodes.empty()) CHECK_EQ(d.nodes.front().next, 7u);
  expect("foo\n> bar\n", {K::Paragraph, K::Text, K::Quote, K::Paragraph, K::Text});
  expect("> foo\n---\n", {K::Quote, K::Paragraph, K::Text, K::Rule});
}

TEST(markdown_lists_and_extensions) {
  for (auto s : {"0. ok\n", "003. ok\n"}) {
    auto d = expect(s, {K::OrderedList, K::Item, K::Paragraph, K::Text}, {"ok"});
    if (!d.nodes.empty()) CHECK_EQ(d.nodes[0].value, s[1] == '.' ? 0u : 3u);
  }
  for (auto s : {"- foo\n- bar\n+ baz\n", "1. foo\n2. bar\n3) baz\n"}) {
    K k = s[0] == '-' ? K::BulletList : K::OrderedList;
    auto d = expect(s,
                    {k, K::Item, K::Paragraph, K::Text, K::Item, K::Paragraph, K::Text, k, K::Item,
                     K::Paragraph, K::Text},
                    {"foo", "bar", "baz"});
    if (d.nodes.size() == 11) CHECK_EQ(d.nodes.front().next, 7u);
  }
  expect("- a\n  - b\n",
         {K::BulletList, K::Item, K::Paragraph, K::Text, K::BulletList, K::Item, K::Paragraph, K::Text});
  auto d = expect("> - [x] ~~完成~~\r\n> - [ ] 待办\n> - [X] 新",
                  {K::Quote, K::BulletList, K::Task, K::Paragraph, K::Strike, K::Text, K::Task, K::Paragraph,
                   K::Text, K::Task, K::Paragraph, K::Text},
                  {"完成", "待办", "新"});
  if (d.nodes.size() == 12) CHECK(d.nodes[2].value && !d.nodes[6].value && d.nodes[9].value);
  expect("[x] 未办 ~a~", {K::Paragraph, K::Text});
  expect("- [x] ~~x~~", {K::BulletList, K::Item, K::Paragraph, K::Text}, {"[x] ~~x~~"},
         {.extensions = false});
}

TEST(markdown_code_and_literal_boundaries) {
  expect("    a simple\n      indented code block\n", {K::CodeBlock, K::CodeLine, K::CodeLine},
         {"a simple", "  indented code block"});
  expect("    foo\nbar\n", {K::CodeBlock, K::CodeLine, K::Paragraph, K::Text}, {"foo", "bar"});
  for (auto s : {"```\n<\n >\n```\n", "~~~\n<\n >\n~~~\n"})
    expect(s, {K::CodeBlock, K::CodeLine, K::CodeLine}, {"<", " >"});
  expect("````\naaa\n```\n``````\n", {K::CodeBlock, K::CodeLine, K::CodeLine}, {"aaa", "```"});
  expect("```\n``` aaa\n```\n", {K::CodeBlock, K::CodeLine}, {"``` aaa"});
  expect("```\n", {K::CodeBlock});
  auto d =
      expect("~~~cpp\r\n# 中文\r\n[a](b)", {K::CodeBlock, K::CodeLine, K::CodeLine}, {"# 中文", "[a](b)"});
  if (!d.nodes.empty()) CHECK_EQ(d.text(d.nodes[0].target), "cpp");
  expect("`foo`\n", {K::Paragraph, K::Code}, {"foo"});
  expect("`` foo ` bar ``\n", {K::Paragraph, K::Code}, {"foo ` bar"});
  expect("`  ``  `\n", {K::Paragraph, K::Code}, {" `` "});
  for (auto s : {"`foo\n", "a * foo bar*\n", "foo_bar_\n", "**未闭合", "<b>原样</b>"})
    expect(s, {K::Paragraph, K::Text});
  for (auto s : {"*foo bar*\n", "_foo bar_\n"}) expect(s, {K::Paragraph, K::Emphasis, K::Text}, {"foo bar"});
  expect("**粗 *斜* 体** __字__",
         {K::Paragraph, K::Strong, K::Text, K::Emphasis, K::Text, K::Text, K::Text, K::Strong, K::Text},
         {"粗 ", "斜", " 体", " ", "字"});
  expect("\\*x\\*", {K::Paragraph, K::Text, K::Text, K::Text}, {"*", "x", "*"});
}

TEST(markdown_link_image_spans) {
  for (auto s : {"[link]()\n", "[link](<>)\n", "[link](</my uri>)\n", "[a](<b)c>)\n"})
    expect(s, {K::Paragraph, K::Link, K::Text});
  expect("[]()\n", {K::Paragraph, K::Link});
  expect("![foo](train.jpg)\n", {K::Paragraph, K::Image, K::Text}, {"foo"});
  expect("![foo](<url>)\n", {K::Paragraph, K::Image, K::Text});
  expect("![](/url)\n", {K::Paragraph, K::Image});
  for (auto s : {"[link](/my uri)\n", "[x](oops", "[a](z(])"}) expect(s, {K::Paragraph, K::Text});
  expect("[link](<foo\\>)\n", {K::Paragraph, K::Text, K::Text, K::Text}, {"[link](<foo", ">", ")"});
  auto d = expect("[**去**](../目录/a(b).md \"标题\") ![🐟](<图 片.png>)",
                  {K::Paragraph, K::Link, K::Strong, K::Text, K::Text, K::Image, K::Text}, {"去", " ", "🐟"});
  if (d.nodes.size() != 7) return;
  CHECK_EQ(d.text(d.nodes[1].target), "../目录/a(b).md");
  CHECK_EQ(d.text(d.nodes[1].content), "**去**");
  CHECK_EQ(d.text(d.nodes[5].target), "图 片.png");
  CHECK_EQ(d.text(d.nodes[5].source), "![🐟](<图 片.png>)");
}

TEST(markdown_gfm_tables) {
  for (auto s :
       {"| foo | bar |\n| --- | --- |\n| baz | bim |\n", "| abc | defghi |\n:-: | -----------:\nbar | baz\n"})
    expect(s, {K::Table, K::Header, K::Cell, K::Text, K::Cell, K::Text, K::Row, K::Cell, K::Text, K::Cell,
               K::Text});
  auto d = expect("甲|乙|丙\n:--|:-:|--:\n\\||**中**\nx|y|z|drop\n\n# end",
                  {K::Table, K::Header, K::Cell, K::Text, K::Cell,   K::Text, K::Cell,    K::Text,
                   K::Row,   K::Cell,   K::Text, K::Cell, K::Strong, K::Text, K::Cell,    K::Row,
                   K::Cell,  K::Text,   K::Cell, K::Text, K::Cell,   K::Text, K::Heading, K::Text},
                  {"甲", "乙", "丙", "|", "中", "x", "y", "z", "end"});
  if (d.nodes.size() == 24) {
    CHECK_EQ(d.nodes[0].next, 22u);
    CHECK_EQ(d.nodes[2].value, static_cast<unsigned>(Alignment::Left));
    CHECK_EQ(d.nodes[11].value, static_cast<unsigned>(Alignment::Center));
    CHECK_EQ(d.nodes[14].value, static_cast<unsigned>(Alignment::Right));
  }
  for (auto s : {"a|b\n|-|", "a|b\n-:|oops", "a|b\n::|--"})
    expect(s, {K::Paragraph, K::Text, K::SoftBreak, K::Text});
  expect("a|b\n:-|--:", {K::Paragraph, K::Text, K::SoftBreak, K::Text}, {}, {.extensions = false});
}

TEST(markdown_source_failures_and_budgets) {
  struct Probe final : ByteSource {
    mutable int reads = 0;
    std::atomic_bool* stop = nullptr;
    uint64_t size() const override { return 65537; }
    bool read_at(uint64_t, std::span<char> s) const override {
      ++reads;
      if (stop) *stop = true;
      std::fill(s.begin(), s.end(), 'a');
      return reads == 1;
    }
  } p;
  failed(parse(p, running, {.bytes = 65536}), Error::Limit);
  CHECK_EQ(p.reads, 0);
  failed(parse(p, running), Error::ReadFailed);
  CHECK_EQ(p.reads, 2);
  std::atomic_bool stop{false};
  p.reads = 0;
  p.stop = &stop;
  failed(parse(p, stop), Error::Cancelled);
  failed(parse(p, stop), Error::Cancelled);
  CHECK_EQ(p.reads, 1);
  failed(read("a\xc2"), Error::InvalidText);
  failed(read(std::string("a\0b", 3)), Error::InvalidText);
  failed(read("x\ny", {.lines = 1}), Error::Limit);
  failed(read("x", {.nodes = 1}), Error::Limit);
  failed(read("> > > abc", {.depth = 2}), Error::Limit);
  failed(read("x|y\n--|--", {.columns = 1}), Error::Limit);
  failed(read("# xyz", {.work = 1}), Error::Limit);
  CHECK(read("x", {.bytes = 1, .lines = 1, .nodes = 2}));
  CHECK(read(std::string(65535, 'a') + "🙂\r\n# 末"));
  failed(read(std::string((8u << 20) + 1, 'a'), {.bytes = 100u << 20}), Error::Limit);
  failed(read(std::string(20000, '['), {.work = 50000}), Error::Limit);
}

TEST(markdown_seeded_full_parse_invariants) {
  std::mt19937 random(54014);
  const std::string_view tokens[] = {"中", "🙂", "\n", "\r\n", "\r", " ",   "> ", "- ", "#",  "___",
                                     "[",  "](", ")",  "|",    "`",  "```", "~~", "*",  "**", "_",
                                     "\\", "!",  ":",  "-",    "x",  "9. ", "\t", "<",  ">"};
  for (int round = 0; round < 800; ++round) {
    std::string s;
    int n = random() % 100;
    while (n--) s += tokens[random() % std::size(tokens)];
    auto a = read(s), b = read(s);
    if (!a || !b || a.document.bytes != s || !valid(a.document) || a.document.nodes != b.document.nodes) {
      std::fprintf(stderr, "bad parse at round %d\n", round);
      CHECK(false);
      return;
    }
  }
}

TEST(markdown_escaped_table_separator_and_nested_emphasis) {
  expect("甲\\|乙\n---", {K::Heading, K::Text, K::Text, K::Text}, {"甲", "|", "乙"});
  expect("**粗 *斜***", {K::Paragraph, K::Strong, K::Text, K::Emphasis, K::Text}, {"粗 ", "斜"});
  expect("*斜 **粗***", {K::Paragraph, K::Emphasis, K::Text, K::Strong, K::Text}, {"斜 ", "粗"});
  expect("***重点***", {K::Paragraph, K::Emphasis, K::Strong, K::Text}, {"重点"});
  expect("~~旧~~和~~新~~", {K::Paragraph, K::Strike, K::Text, K::Text, K::Strike, K::Text},
         {"旧", "和", "新"});
  expect("~~~\n|a|b|\n|-|-|\n~~~", {K::CodeBlock, K::CodeLine, K::CodeLine}, {"|a|b|", "|-|-|"});
}

TEST(markdown_ranges_limit_guards) {
  auto s = std::string(65535, 'x') + "🙂\r\n## 末";
  auto d = expect(s, {K::Paragraph, K::Text, K::Heading, K::Text});
  if (d.nodes.size() != 4) return;
  CHECK_EQ(d.nodes[1].content.end, 65539u);
  CHECK_EQ(d.nodes[3].content, (Span{65544, 65547}));
  failed(read(std::string(33, '>') + "x", {.depth = 200}), Error::Limit);
  failed(read(std::string(262145, '\n'), {.lines = 300000}), Error::Limit);
  failed(read("**x**", {.nodes = 2}), Error::Limit);
  CHECK(read("**x**", {.nodes = 3}));
  std::string header, delimiter;
  for (int i = 0; i < 256; ++i) {
    header += "|a";
    delimiter += "|-";
  }
  CHECK(read(header + "\n" + delimiter));
  failed(read(header + "|b\n" + delimiter + "|-", {.columns = 300}), Error::Limit);
}

TEST(markdown_allocation_failure_discards_partial_input) {
  struct Exhausted final : ByteSource {
    mutable int reads = 0;
    uint64_t size() const override { return 65537; }
    bool read_at(uint64_t offset, std::span<char> bytes) const override {
      ++reads;
      if (offset != 0) throw std::bad_alloc{};
      std::fill(bytes.begin(), bytes.end(), 'a');
      return true;
    }
  } source;
  failed(parse(source, running), Error::NoMemory);
  CHECK_EQ(source.reads, 2);
  expect("# 恢复", {K::Heading, K::Text}, {"恢复"});
}
