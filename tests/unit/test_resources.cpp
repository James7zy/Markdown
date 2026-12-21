#include "markdown/resources.hpp"

#include <algorithm>
#include <random>
#include <optional>

#include "test.hpp"

using namespace markdow;
using namespace markdow::md;

namespace {
using E = ResourceError;
using A = LinkAction;
const std::atomic_bool running{false};
Document parsed(std::string source) {
  auto result = parse(*memory_source(std::move(source)), running);
  CHECK(result);
  return std::move(result.document);
}
size_t index_of(const Document& doc, Kind kind) {
  for (size_t i = 0; i < doc.nodes.size(); ++i)
    if (doc.nodes[i].kind == kind) return i;
  CHECK(false);
  return doc.nodes.size();
}
Document sample(std::string_view raw, bool image = false) {
  auto doc = parsed(std::string(image ? "![示例](<" : "[示例](<") + std::string(raw) + ">)");
  auto index = index_of(doc, image ? Kind::Image : Kind::Link);
  if (index < doc.nodes.size()) CHECK_EQ(doc.text(doc.nodes[index].target), raw);
  return doc;
}
LinkResult activated(std::string_view raw, bool directory = true) {
  auto d = sample(raw);
  return resolve_link(d, index_of(d, Kind::Link), A::Activate, directory);
}

constexpr std::string_view png = "\x89PNG\r\n\x1a\n";
constexpr std::string_view jpeg = "\xff\xd8\xff\xe0";
struct Fake final : ImageAdapter {
  std::string data{png}, name;
  mutable uint64_t time = 0;
  int opens = 0, probes = 0, decodes = 0;
  uint32_t open_ms = 0, inspect_ms = 0, decode_ms = 0;
  Extent size{2, 3};
  Raster type = Raster::Png;
  std::optional<E> fail_open;
  bool fail_probe = false, fail_decode = false, short_decode = false, oom = false;
  std::shared_ptr<const ByteSource> file;

  uint64_t now_ms() const override { return time; }
  std::expected<std::shared_ptr<const ByteSource>, E> open_local(std::string_view relative) override {
    ++opens;
    name = relative;
    time += open_ms;
    if (oom) throw std::bad_alloc{};
    if (fail_open) return std::unexpected(*fail_open);
    return file ? file : memory_source(data);
  }
  std::expected<Extent, E> inspect(Raster format, std::span<const char> bytes) override {
    ++probes;
    time += inspect_ms;
    CHECK_EQ(format, type);
    CHECK_EQ(std::string_view(bytes.data(), bytes.size()), data);
    if (fail_probe) return std::unexpected(E::Corrupt);
    return size;
  }
  std::expected<size_t, E> decode(Raster format, std::span<const char> bytes, Extent extent,
                                  std::span<uint32_t> output) override {
    ++decodes;
    time += decode_ms;
    CHECK(format == type && extent.width == size.width && extent.height == size.height);
    CHECK_EQ(bytes.size(), data.size());
    CHECK_EQ(output.size(), uint64_t(size.width) * size.height);
    std::fill(output.begin(), output.end(), 0xff101020u);
    if (fail_decode) return std::unexpected(E::Corrupt);
    return output.size() - short_decode;
  }
};

ImageResult picture(Fake& backend, std::string_view raw = "图.png", ImageLimits budget = {}) {
  auto d = sample(raw, true);
  return load_image(d, index_of(d, Kind::Image), &backend, running, budget);
}
}  // namespace

TEST(resources_display_and_user_activation) {
  auto d = parsed(
      "<script>原样文字</script>\n\n[网站](HtTpS://docs.example:443/a%20b?q=1#片段)\n\n`[示例](https://"
      "test.invalid)`");
  auto i = index_of(d, Kind::Link);
  CHECK_EQ(std::count_if(d.nodes.begin(), d.nodes.end(), [](auto n) { return n.kind == Kind::Link; }), 1);
  CHECK_EQ(d.text(d.nodes[1].content), "<script>原样文字</script>");
  CHECK(resolve_link(d, i, A::Display, true) == std::unexpected(E::Inactive));
  auto result = resolve_link(d, i, A::Activate, false);
  CHECK(result && result->kind == LinkKind::Web &&
        result->destination == "HtTpS://docs.example:443/a%20b?q=1#片段");
  CHECK(activated("http://example.org/文档", false));
  CHECK(!resolve_link(d, d.nodes.size(), A::Activate, true));
  CHECK(!resolve_link(d, 0, A::Activate, true));
  d.nodes[i].target.end = UINT32_MAX;
  CHECK(!resolve_link(d, i, A::Activate, true));
  d.nodes[i].target = {0, 3};
  CHECK(!resolve_link(d, i, A::Activate, true));
}

TEST(resources_local_link_scopes_and_anchor) {
  auto a = activated("#标题", false);
  CHECK(a && a->kind == LinkKind::Fragment && a->anchor == "标题" && a->destination.empty());
  auto b = activated("./章节/../图%20文/开头.MD#一%20二");
  CHECK(b && b->kind == LinkKind::Markdown && b->destination == "图 文/开头.MD" && b->anchor == "一 二");
  auto c = activated("目录/文 档.markdown");
  CHECK(c && c->kind == LinkKind::Markdown && c->destination == "目录/文 档.markdown");
  CHECK(activated("note.md", false) == std::unexpected(E::NoDirectory));
  CHECK(activated("../note.md") == std::unexpected(E::OutsideRoot));
  CHECK(!activated("a/../../note.md"));
  CHECK(!activated("draft.md/"));
  CHECK(!activated("file.md/."));
  CHECK(!activated("x.png"));
  CHECK(!activated(""));
}

TEST(resources_only_supported_web_addresses) {
  for (auto raw : {"https:",
                   "http://",
                   "https:///a",
                   "https://a b/",
                   "https://foo:0/",
                   "https://a:65536",
                   "https://a:",
                   "https://u@a",
                   "https://a..b",
                   "http://-bad.example",
                   "https://a/100%",
                   "https://a/%0d",
                   "https://a/%00",
                   "https://host\\x",
                   "ftp://a/",
                   "mailto:a@example.org",
                   "file:///c:/note.md",
                   "javascript:alert(1)",
                   "data:text/plain,a",
                   "//host/file.md"})
    CHECK(!activated(raw));
  CHECK(activated("HTTP://localhost:1"));
  CHECK(activated("https://a.b:65535/a%2Fb"));
}

TEST(resources_nonlocal_or_ambiguous_images_never_touch_provider) {
  Fake f;
  for (auto raw : {"https://example.org/a.png",
                   "//host/图.png",
                   "/tmp/a.png",
                   "C:/img.jpg",
                   "file:img.png",
                   "../图.png",
                   "%2e%2e/图.png",
                   "x/../../a.jpg",
                   "a//x.png",
                   "a%2Fx.png",
                   "a%5cx.png",
                   "a%2520b.png",
                   "a%00b.png",
                   "q%ff.png",
                   "a%.png",
                   "a.png:stream",
                   "img.png?x",
                   "img.png#thumb",
                   "x.svg",
                   "test.gif",
                   "a.exe",
                   "con.png",
                   "COM¹.jpg",
                   "ctrl/NUL.png",
                   "prn .png",
                   "x./b.png",
                   "x /b.png",
                   "a.png/..",
                   "dir\\x.jpg",
                   "a%3Ab.png",
                   "data:image/png;base64,AA"})
    CHECK(!picture(f, raw));
  CHECK(!picture(f, std::string(4096, 'a') + ".png"));
  std::string path;
  for (int k = 0; k < 64; ++k) path += "x/";
  CHECK(!picture(f, path + "a.png"));
  auto d = sample("x.png", true);
  auto i = index_of(d, Kind::Image);
  CHECK(!resolve_link(d, i, A::Activate, true));
  CHECK(load_image(d, i, nullptr, running) == std::unexpected(E::NoDirectory));
  CHECK(!load_image(d, 0, &f, running));
  CHECK_EQ(f.opens, 0);
  CHECK_EQ(f.probes, 0);
}

TEST(resources_image_output_and_isolation) {
  Fake f;
  auto d = parsed("![走失](bad.png) ![海🌊](<./笔记/../图%20片/海 (1).PNG>)");
  const auto bytes = d.bytes;
  const auto nodes = d.nodes;
  auto first = index_of(d, Kind::Image);
  f.fail_open = E::Unavailable;
  CHECK(load_image(d, first, &f, running) == std::unexpected(E::Unavailable));
  f.fail_open = E::OutsideRoot;
  CHECK(load_image(d, first, &f, running) == std::unexpected(E::OutsideRoot));
  CHECK(!f.probes && !f.decodes);
  f.fail_open.reset();
  auto next = first + 1;
  while (next < d.nodes.size() && d.nodes[next].kind != Kind::Image) ++next;
  auto ok = load_image(d, next, &f, running);
  CHECK(ok && ok->size.width == 2 && ok->size.height == 3 &&
        ok->bgra == std::vector<uint32_t>(6, 0xff101020u));
  CHECK_EQ(f.name, "图 片/海 (1).PNG");
  CHECK_EQ(f.decodes, 1);
  CHECK_EQ(d.bytes, bytes);
  CHECK_EQ(d.nodes, nodes);
  f.type = Raster::Jpeg;
  f.data = jpeg;
  CHECK(picture(f, "img.JPEG"));
  CHECK(picture(f, "img.jpg"));
}

TEST(resources_image_limits_fail_before_decode) {
  Fake f;
  CHECK(picture(f, "a.png", {.bytes = 7}) == std::unexpected(E::Limit));
  CHECK(picture(f, "a.jpg") == std::unexpected(E::Corrupt));
  CHECK_EQ(f.probes, 0);
  CHECK(picture(f, "a.png", {.side = 2}) == std::unexpected(E::Limit));
  CHECK(picture(f, "a.png", {.pixels = 5}) == std::unexpected(E::Limit));
  CHECK(picture(f, "a.png", {.memory = 31}) == std::unexpected(E::Limit));
  f.size = {0, 20};
  CHECK(picture(f) == std::unexpected(E::Corrupt));
  f.size = {UINT32_MAX, UINT32_MAX};
  CHECK(picture(f, "a.png", {.side = UINT32_MAX, .pixels = UINT32_MAX}) == std::unexpected(E::Limit));
  f.size = {8193, 1};
  CHECK(picture(f, "a.png", {.side = 8193}) == std::unexpected(E::Limit));
  f.size = {4096, 2049};
  CHECK(picture(f, "a.png", {.pixels = UINT32_MAX}) == std::unexpected(E::Limit));
  CHECK_EQ(f.decodes, 0);
  f.size = {2, 3};
  CHECK(picture(f, "a.png", {.bytes = 8, .side = 3, .pixels = 6, .memory = 32}));
  CHECK_EQ(f.decodes, 1);
}

TEST(resources_time_and_failure_do_not_publish_partial_pixels) {
  Fake f;
  f.oom = true;
  CHECK(picture(f) == std::unexpected(E::NoMemory));
  f.oom = false;
  f.open_ms = 2000;
  CHECK(picture(f, "a.png", {.millis = 3000}) == std::unexpected(E::TimedOut));
  CHECK(!f.probes);
  f.open_ms = 0;
  f.inspect_ms = 50;
  CHECK(picture(f, "a.png", {.millis = 50}) == std::unexpected(E::TimedOut));
  CHECK(!f.decodes);
  f.inspect_ms = 0;
  f.fail_probe = true;
  CHECK(picture(f) == std::unexpected(E::Corrupt));
  CHECK(!f.decodes);
  f.fail_probe = false;
  f.fail_decode = true;
  CHECK(picture(f) == std::unexpected(E::Corrupt));
  f.fail_decode = false;
  f.short_decode = true;
  CHECK(picture(f) == std::unexpected(E::Corrupt));
  f.short_decode = false;
  f.decode_ms = 51;
  CHECK(picture(f, "a.png", {.millis = 50}) == std::unexpected(E::TimedOut));
  CHECK(picture(f));
}

TEST(resources_chunked_reads_and_cancellation) {
  struct File final : ByteSource {
    mutable int reads = 0;
    std::atomic_bool* stop = nullptr;
    uint64_t n = 65537;
    uint64_t size() const override { return n; }
    bool read_at(uint64_t offset, std::span<char> out) const override {
      ++reads;
      CHECK(out.size() <= 65536);
      if (offset) return false;
      if (stop) *stop = true;
      std::copy(png.begin(), png.end(), out.begin());
      return true;
    }
  };
  auto file = std::make_shared<File>();
  Fake f;
  f.file = file;
  auto d = sample("x.png", true);
  auto i = index_of(d, Kind::Image);
  std::atomic_bool stop{true};
  CHECK(load_image(d, i, &f, stop) == std::unexpected(E::Cancelled));
  CHECK_EQ(f.opens, 0);
  stop = false;
  file->n = (8u << 20) + 1;
  CHECK(load_image(d, i, &f, stop, {.bytes = UINT32_MAX}) == std::unexpected(E::Limit));
  CHECK_EQ(file->reads, 0);
  file->n = 65537;
  CHECK(load_image(d, i, &f, stop) == std::unexpected(E::Unavailable));
  CHECK_EQ(file->reads, 2);
  file->reads = 0;
  file->stop = &stop;
  CHECK(load_image(d, i, &f, stop) == std::unexpected(E::Cancelled));
  CHECK_EQ(file->reads, 1);
  CHECK(!f.probes && !f.decodes);
}

TEST(resources_seeded_remote_rejection_and_determinism) {
  std::mt19937 g(15014);
  Fake f;
  const std::string_view parts[] = {"中",  "%2f", "/", "..",  "...", " ", "x",        "1",
                                    "%25", "a",   ":", "%00", "?",   "#", "%E4%B8%AD"};
  for (int k = 0; k < 500; ++k) {
    std::string s = "https://example.org/";
    int n = g() % 30;
    while (n--) s += parts[g() % std::size(parts)];
    s += "x.png";
    auto d = sample(s, true);
    auto i = index_of(d, Kind::Image);
    auto a = load_image(d, i, &f, running);
    auto b = load_image(d, i, &f, running);
    CHECK(!a && !b && a.error() == b.error());
  }
  CHECK_EQ(f.opens, 0);
  CHECK(picture(f, "example.org/x.png"));
  CHECK_EQ(f.opens, 1);
}

// Direction controls can make a confirmed address read differently from what opens (gate-2 finding, MKD-23 4a).
TEST(resources_web_refuses_raw_bidirectional_controls) {
  for (auto control : {"\u061c", "\u200e", "\u200f", "\u202a", "\u202b", "\u202c", "\u202d", "\u202e",
                       "\u2066", "\u2067", "\u2068", "\u2069"})
    CHECK(!activated(std::string("https://a.example/") + control + "gpj.exe"));
  auto encoded = activated("https://a.example/%E2%80%AEgpj.exe");
  CHECK(encoded && encoded->kind == LinkKind::Web);
}

TEST(resources_web_unicode_separators_and_encoded_controls) {
  for (auto separator : {" ", "\u00a0", "\u1680", "\u2000", "\u2002", "\u200a", "\u2028", "\u2029", "\u202f",
                         "\u205f", "\u3000", "\u0080", "\u0085", "\u009f", "%C2%85", "%5C"}) {
    CHECK(!activated(std::string("https://a.example/中") + separator + "文"));
  }
  for (auto raw : {"https://a.example/中文", "https://a.example/%20", "https://a.example/%E3%80%80",
                   "https://a.example/%2F", "https://a.example/📝"}) {
    auto web = activated(raw);
    CHECK(web && web->kind == LinkKind::Web && web->destination == raw);
  }
}
