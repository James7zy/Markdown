// MKD-76a: a picture becomes a new file beside the document, and a link that the reading mode can follow.
#include "editor/image_store.hpp"

#include <filesystem>
#include <set>
#include <thread>

#include "markdown/reading.hpp"
#include "markdown/resources.hpp"
#include "platform/platform.hpp"
#include "test.hpp"
#include "test_temp.hpp"
#ifndef _WIN32
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace markdow;
namespace fs = std::filesystem;

namespace {
std::string utf8(const fs::path& p) {
  auto u = p.generic_u8string();
  return {u.begin(), u.end()};
}
std::string be(uint32_t n) {
  return {static_cast<char>(n >> 24), static_cast<char>(n >> 16), static_cast<char>(n >> 8), static_cast<char>(n)};
}
// Framing, checksums and the head of the data are real: that is all that is looked at before a file is written.
std::string chunk(std::string body) {  // type and data, between their length and their checksum
  uint32_t crc = ~0u;
  for (const unsigned char c : body) {
    crc ^= c;
    for (int i = 0; i < 8; ++i) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0);
  }
  return be(static_cast<uint32_t>(body.size() - 4)) + body + be(~crc);
}
std::string png(uint32_t w, uint32_t h, size_t data = 2) {
  std::string pixels("\x78\x9c");
  pixels.resize(data, 'x');
  return "\x89PNG\r\n\x1a\n" + chunk("IHDR" + be(w) + be(h) + std::string("\x08\x06\0\0\0", 5)) + chunk("IDAT" + pixels) + chunk("IEND");
}
const std::string kJpeg("\xff\xd8\xff\xc0\0\x0b\x08\0\x02\0\x03\x01\x01\x11\0\xff\xda\0\x08\x01\x01\0\0\x3f\0\x12\xff\xd9", 28);

std::string document(const char* dir) {
  const auto root = mt::fixtures.root() / "图片 库" / dir;
  fs::create_directories(root);
  return utf8(root / "文 档.md");
}
std::string content(const std::string& doc, const std::string& relative) {
  const auto f = platform::open_document_resource(doc, relative);
  if (!f) return "unreadable";
  std::string s(f->size(), '\0');
  return f->read_at(0, s) ? s : "unreadable";
}
size_t files(const std::string& doc) {  // everything beside the document
  size_t n = 0;
  for (const auto& e : fs::recursive_directory_iterator(fs::path(std::u8string(doc.begin(), doc.end())).parent_path())) n += e.path() != "";
  return n;
}
StoreError error(const std::string& doc, std::string_view name, const std::string& bytes) {
  const auto r = store_image(doc, name, bytes);
  CHECK(!r);
  return r ? StoreError{} : r.error().error;
}
}  // namespace

TEST(image_store_writes_a_new_file_each_time) {
  const auto doc = document("new");
  const auto a = png(2, 3), b = png(4, 5);
  CHECK_EQ(store_image(doc, "图 (1)", a).value_or(""), std::string("assets/图 (1).png"));
  CHECK_EQ(store_image(doc, "图 (1)", b).value_or(""), std::string("assets/图 (1)-2.png"));
  CHECK_EQ(store_image(doc, "图 (1)", kJpeg).value_or(""), std::string("assets/图 (1).jpg"));
  CHECK_EQ(store_image(doc, "图 (1)", a).value_or(""), std::string("assets/图 (1)-3.png"));
  CHECK(content(doc, "assets/图 (1).png") == a);
  CHECK(content(doc, "assets/图 (1)-2.png") == b);
  CHECK(content(doc, "assets/图 (1).jpg") == kJpeg);
  CHECK_EQ(files(doc), 5u);  // with the directory; no temporary file is left
}

TEST(image_store_makes_names_that_can_be_read) {
  const auto doc = document("names");
  const std::pair<const char*, const char*> names[] = {
      {"50%", "50_"},      {"a/b\\c:d", "a_b_c_d"}, {"*?\"<>|", "______"}, {"a\nb\x7f", "a_b_"}, {"a.b", "a.b"},
      {"", "image"},       {"con", "image-2"},      {"LPT1.x", "image-3"},  {"\xff", "image-4"},   {" a ", " a "},
      {"..", "..."}};
  for (const auto& [name, stem] : names) {
    const auto got = store_image(doc, name, png(1, 1));
    CHECK_EQ(got.value_or(got ? "" : "failed: " + got.error().detail), "assets/" + std::string(stem) + (std::string(name) == ".." ? "png" : ".png"));
  }
}

TEST(image_store_takes_only_what_the_reading_mode_shows) {
  const auto doc = document("limits");
  CHECK(error(doc, "a", "") == StoreError::Format);
  CHECK(error(doc, "a", "GIF89a") == StoreError::Format);
  CHECK(error(doc, "a", png(2, 2).substr(0, 50)) == StoreError::Format);
  CHECK(error(doc, "a", png(8193, 1)) == StoreError::Limit);
  CHECK(error(doc, "a", png(1, 8193)) == StoreError::Limit);
  CHECK(error(doc, "a", png(4096, 2049)) == StoreError::Limit);
  const size_t frame = png(1, 1, 0).size();
  CHECK(error(doc, "a", png(1, 1, (8u << 20) - frame + 1)) == StoreError::Limit);
  CHECK_EQ(files(doc), 0u);  // not even the directory
  CHECK(store_image(doc, "a", png(1, 1, (8u << 20) - frame)).has_value());
  CHECK(store_image(doc, "b", png(4096, 2048)).has_value());
  CHECK(store_image(doc, "c", png(8192, 1)).has_value());
}

TEST(image_store_reports_a_directory_that_cannot_be) {
  const auto doc = document("blocked");
  const auto assets = doc.substr(0, doc.rfind('/')) + "/assets";
  CHECK(platform::write_file(assets, "mine"));
  CHECK(error(doc, "a", png(1, 1)) == StoreError::Directory);
  CHECK_EQ(content(doc, "assets"), std::string("mine"));
  CHECK_EQ(files(doc), 1u);
  for (const char* relative : {"", "relative.md", "build/relative.md"}) CHECK(error(relative, "a", png(1, 1)) == StoreError::Unreadable);
  CHECK(!fs::exists("build/assets") && !fs::exists("assets"));
}

TEST(image_store_passes_a_directory_with_that_name) {
  const auto doc = document("taken");
  CHECK(platform::make_dirs(doc.substr(0, doc.rfind('/')) + "/assets/a.png"));
  CHECK_EQ(store_image(doc, "a", png(1, 1)).value_or(""), std::string("assets/a-2.png"));
}

TEST(image_store_does_not_bring_a_directory_back) {
  const auto doc = document("moved");
  const fs::path dir = fs::path(std::u8string(doc.begin(), doc.end())).parent_path();
  fs::remove(dir);
  CHECK(error(doc, "a", png(1, 1)) == StoreError::Directory);
  CHECK(!fs::exists(dir));
}

TEST(image_store_shortens_a_long_name) {
  const auto doc = document("long");
  std::string name;
  for (int i = 0; i < 100; ++i) name += "图";
  name[0] = 'a', name[1] = 'b', name[2] = '-';  // then 180 bytes would end inside a character
  name.erase(1, 1);
  for (int i = 0; i < 2; ++i) {
    const auto got = store_image(doc, name, png(1, 1));
    CHECK(got && got->starts_with("assets/a-图图图") && content(doc, *got) == png(1, 1));
  }
}

// Another program that replaces each new picture at once, as an optimizer or a sync tool may (gate-2 B1).
TEST(image_store_never_deletes_the_file_of_another) {
  const auto doc = document("replaced");
  const fs::path dir = fs::path(std::u8string(doc.begin(), doc.end())).parent_path();
  // As long as the picture: only its content tells that it is another file.
  const std::string picture = png(1, 1), other_file(picture.size(), 'm');
  int replaced = 0, lost = 0, kept = 0;
  // Most are replaced before they are read back, and that must be seen: go on until it was.
  for (int i = 0; i < 200 || (replaced && !kept && i < 2000); ++i) {
    const auto target = dir / "assets" / "a.png", mine = dir / "mine";
    CHECK(platform::write_file(utf8(mine), other_file));
    std::atomic_bool stop{false}, done{false};
    std::thread other([&] {
      std::error_code ec;
      while (!stop && !done) {
        if (!fs::exists(target, ec)) continue;
        fs::rename(mine, target, ec);
        if (!ec) done = true;
      }
    });
    const auto got = store_image(doc, "a", picture);
    stop = true;
    other.join();
    if (done) {
      ++replaced;
      lost += content(doc, "assets/a.png") != other_file;
    }
    kept += !got;
    if (!got) CHECK(got.error().error == StoreError::Kept && got.error().detail == "assets/a.png");
    fs::remove(target);
    fs::remove(mine);
  }
  if (!replaced) std::fprintf(stderr, "no picture was replaced in time\n");
  CHECK_EQ(lost, 0);
  if (replaced) CHECK(kept > 0);
}

TEST(image_store_two_writers_never_share_a_name) {
  const auto doc = document("two");
  std::vector<std::string> names[2];
  const auto write = [&](int who) {
    for (int i = 0; i < 20; ++i) names[who].push_back(store_image(doc, "a", png(who + 1, i + 1)).value_or(""));
  };
  std::thread other(write, 1);
  write(0);
  other.join();
  std::set<std::string> all;
  for (int who = 0; who < 2; ++who)
    for (int i = 0; i < 20; ++i) {
      all.insert(names[who][i]);
      CHECK(content(doc, names[who][i]) == png(who + 1, i + 1));
    }
  CHECK_EQ(all.size(), 40u);
}

#ifndef _WIN32
TEST(image_store_failures_leave_nothing_behind) {
  const auto doc = document("failures");
  const auto dir = doc.substr(0, doc.rfind('/'));
  // As on a full disk: the write itself fails.
  struct rlimit old{};
  ::getrlimit(RLIMIT_FSIZE, &old);
  const auto handler = ::signal(SIGXFSZ, SIG_IGN);
  struct rlimit small = old;
  small.rlim_cur = 4096;
  ::setrlimit(RLIMIT_FSIZE, &small);
  const auto r = store_image(doc, "a", png(1, 1, 100000));
  ::setrlimit(RLIMIT_FSIZE, &old);
  ::signal(SIGXFSZ, handler);
  CHECK(!r && r.error().error == StoreError::Write && !r.error().detail.empty());
  CHECK_EQ(files(doc), 1u);  // the empty directory
  fs::remove(dir + "/assets");
  if (::geteuid() != 0) {
    ::chmod(dir.c_str(), 0555);
    CHECK(error(doc, "a", png(1, 1)) == StoreError::Directory);
    ::chmod(dir.c_str(), 0755);
    CHECK_EQ(files(doc), 0u);
    CHECK(platform::make_dirs(dir + "/assets"));
    ::chmod((dir + "/assets").c_str(), 0555);
    CHECK(error(doc, "a", png(1, 1)) == StoreError::Write);
    ::chmod((dir + "/assets").c_str(), 0755);
    CHECK_EQ(files(doc), 1u);  // the directory was there before
    fs::remove(dir + "/assets");
  }
  // The reading mode follows no links, so the picture would not be seen.
  const auto away = document("away");
  fs::create_directory_symlink(fs::path(away).parent_path(), dir + "/assets");
  CHECK(error(doc, "a", png(1, 1)) == StoreError::Unreadable);
  CHECK_EQ(files(away), 0u);
}
#endif

TEST(image_link_gives_back_both_texts) {
  struct Seen final : md::ImageAdapter {
    std::string path;
    uint64_t now_ms() const override { return 1; }
    std::expected<std::shared_ptr<const ByteSource>, md::ResourceError> open_local(std::string_view p) override {
      path = p;
      return std::unexpected(md::ResourceError::Unavailable);
    }
    std::expected<md::Extent, md::ResourceError> inspect(md::Raster, std::span<const char>) override { return md::Extent{}; }
    std::expected<size_t, md::ResourceError> decode(md::Raster, std::span<const char>, md::Extent, std::span<uint32_t>) override {
      return 0;
    }
  };
  CHECK_EQ(image_link("图片", "assets/image-20261224-153012.png"), std::string("![图片](assets/image-20261224-153012.png)"));
  CHECK_EQ(image_link("a&b~c<d", "a.png"), std::string("![a\\&b\\~c\\<d](a.png)"));
  CHECK_EQ(image_link("a [b]", "assets/我 的.png"), std::string("![a \\[b\\]](assets/我%20的.png)"));
  CHECK_EQ(image_link("*a*", "assets/a.png"), std::string("![\\*a\\*](assets/a.png)"));
  for (std::string name : {"a", "图 片", "a(b", "a)b", "(a)", "a#b", "a&amp;b", "a&b", "a'b", "a;b=c+d,e", "a[b]c",
                           "a]b", "![x](y)", "`a`", "_b_ ~c~", "a_b_c", "$x$", "a{b}", "a@b.c", "a~b", "a^b", "é", "🙂",
                           "a　b", "a\u00a0b", "...a", "-a", "a!"}) {
    const std::string path = "assets/" + name + ".png", text = "前 " + image_link(name, path) + " 后";
    std::atomic_bool stop{false};
    const auto parsed = md::parse(*memory_source(text), stop);
    CHECK(parsed);
    int found = 0;
    for (size_t i = 0; i < parsed.document.nodes.size(); ++i) {
      if (parsed.document.nodes[i].kind != md::Kind::Image) continue;
      ++found;
      Seen seen;
      md::load_image(parsed.document, i, &seen, stop);
      CHECK_EQ(seen.path, path);
    }
    CHECK_EQ(found, 1);
    const auto shown = md::make_reading(*memory_source(text), stop);
    CHECK(shown.has_value());
    if (shown) CHECK(shown->text.find(name) != std::string::npos);
  }
}
