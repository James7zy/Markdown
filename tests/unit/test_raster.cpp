#include "markdown/raster.hpp"
#include "test.hpp"
#ifdef _WIN32
#include "app/win32/local_image.hpp"
#include "platform/platform.hpp"
#include "test_temp.hpp"
#include <thread>
#endif

using namespace markdow;
using namespace markdow::md;
namespace {
using E = ResourceError;
// Fixed FFmpeg fixtures. Top row opaque red and half-transparent green. Bottom row clear and blue.
// JPEG is a uniform red, 16 x 8. No fixture generator or decoder is required for the host tests.
constexpr char png_bytes[] =
    "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52\x00\x00\x00\x02"
    "\x00\x00\x00\x02\x08\x06\x00\x00\x00\x72\xb6\x0d\x24\x00\x00\x00\x09\x70\x48\x59"
    "\x73\x00\x00\x00\x00\x00\x00\x00\x01\x00\x84\x79\x17\x73\x00\x00\x00\x15\x49\x44"
    "\x41\x54\x78\x9c\x63\xf8\xcf\xc0\xf0\x1f\x08\x1b\x18\x40\x34\x10\xff\x07\x00\x38"
    "\xde\x06\x7b\xfd\xcf\x1f\x86\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82";
const std::string png(png_bytes, sizeof(png_bytes) - 1);
constexpr char jpeg_bytes[] =
    "\xff\xd8\xff\xe0\x00\x10\x4a\x46\x49\x46\x00\x01\x02\x00\x00\x01\x00\x01\x00\x00"
    "\xff\xfe\x00\x10\x4c\x61\x76\x63\x36\x30\x2e\x33\x31\x2e\x31\x30\x32\x00\xff\xdb"
    "\x00\x43\x00\x08\x04\x04\x04\x04\x04\x05\x05\x05\x05\x05\x05\x06\x06\x06\x06\x06"
    "\x06\x06\x06\x06\x06\x06\x06\x06\x07\x07\x07\x08\x08\x08\x07\x07\x07\x06\x06\x07"
    "\x07\x08\x08\x08\x08\x09\x09\x09\x08\x08\x08\x08\x09\x09\x0a\x0a\x0a\x0c\x0c\x0b"
    "\x0b\x0e\x0e\x0e\x11\x11\x14\xff\xc4\x00\x4c\x00\x01\x01\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x06\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x06\x07\x10\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x11\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\xff\xc0\x00\x11\x08\x00\x08\x00\x10\x03\x01\x22\x00\x02\x11"
    "\x00\x03\x11\x00\xff\xda\x00\x0c\x03\x01\x00\x02\x11\x03\x11\x00\x3f\x00\x8b\x00"
    "\x51\x7f\x7f\xff\xd9";
const std::string jpeg(jpeg_bytes, sizeof(jpeg_bytes) - 1);
// 32 x 16 progressive JPEG, cyan on the left and magenta on the right (Pillow 10.2).
constexpr char progressive_bytes[] =
    "\xff\xd8\xff\xe0\x00\x10\x4a\x46\x49\x46\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00"
    "\xff\xdb\x00\x43\x00\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01\x01"
    "\x02\x02\x01\x01\x01\x01\x03\x02\x02\x02\x02\x03\x03\x04\x04\x03\x03\x03\x03\x04"
    "\x04\x06\x05\x04\x04\x05\x04\x03\x03\x05\x07\x05\x05\x06\x06\x06\x06\x06\x04\x05"
    "\x07\x07\x07\x06\x07\x06\x06\x06\x06\xff\xdb\x00\x43\x01\x01\x01\x01\x01\x01\x01"
    "\x03\x02\x02\x03\x06\x04\x03\x04\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06"
    "\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06"
    "\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\x06\xff\xc2"
    "\x00\x11\x08\x00\x10\x00\x20\x03\x01\x11\x00\x02\x11\x01\x03\x11\x01\xff\xc4\x00"
    "\x16\x00\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x09"
    "\x08\xff\xc4\x00\x16\x01\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x08\x0a\xff\xda\x00\x0c\x03\x01\x00\x02\x10\x03\x10\x00\x00\x01\xd9"
    "\x95\x66\x7f\xc4\xd7\xa9\x37\x58\x29\x44\xb7\x85\x31\x35\xea\x4d\xd6\x0f\xff\xc4"
    "\x00\x14\x10\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x30"
    "\xff\xda\x00\x08\x01\x01\x00\x01\x05\x02\x0f\xff\xc4\x00\x14\x11\x01\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x30\xff\xda\x00\x08\x01\x03\x01"
    "\x01\x3f\x01\x0f\xff\xc4\x00\x14\x11\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x30\xff\xda\x00\x08\x01\x02\x01\x01\x3f\x01\x0f\xff\xc4\x00"
    "\x14\x10\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x30\xff"
    "\xda\x00\x08\x01\x01\x00\x06\x3f\x02\x0f\xff\xc4\x00\x14\x10\x01\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x30\xff\xda\x00\x08\x01\x01\x00\x01"
    "\x3f\x21\x0f\xff\xda\x00\x0c\x03\x01\x00\x02\x00\x03\x00\x00\x00\x10\x00\x00\x00"
    "\xff\xc4\x00\x14\x11\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x30\xff\xda\x00\x08\x01\x03\x01\x01\x3f\x10\x0f\xff\xc4\x00\x14\x11\x01\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x30\xff\xda\x00\x08\x01"
    "\x02\x01\x01\x3f\x10\x0f\xff\xc4\x00\x14\x10\x01\x00\x00\x00\x00\x00\x00\x00\x00"
    "\x00\x00\x00\x00\x00\x00\x00\x30\xff\xda\x00\x08\x01\x01\x00\x01\x3f\x10\x0f\xff"
    "\xd9";
const std::string multi(progressive_bytes, sizeof(progressive_bytes) - 1);
}  // namespace

TEST(raster_progressive_scan_boundaries) {
  auto dims = inspect_raster(Raster::Jpeg, multi);
  CHECK(dims && dims->width == 32 && dims->height == 16);
  size_t scans = 0;
  for (auto i = multi.find("\xff\xda"); i != std::string::npos; i = multi.find("\xff\xda", i + 2)) {
    ++scans;
    auto partial = multi.substr(0, i + 4) + "\xff\xd9";
    CHECK(!inspect_raster(Raster::Jpeg, partial));
    auto broken = multi;
    broken[i + 2] = broken[i + 3] = '\xff';
    CHECK(!inspect_raster(Raster::Jpeg, broken));
  }
  CHECK(scans > 1);
  auto repeated = jpeg + jpeg;
  CHECK(!inspect_raster(Raster::Jpeg, repeated));
}

TEST(raster_baseline_scan_needs_image_data) {
  auto offset = jpeg.find("\xff\xda");
  CHECK(offset != std::string::npos);
  if (offset == std::string::npos) return;
  auto partial = jpeg.substr(0, offset + 14) + std::string("\xff\x00\xff\xd9", 4);
  CHECK(partial.ends_with("\xff\xd9"));
  CHECK(!inspect_raster(Raster::Jpeg, partial));
  partial = jpeg;
  CHECK(inspect_raster(Raster::Jpeg, partial));
}

// Windows' decoder reports success for damaged pixels, Wine's does not (MKD-85): the damage must be found here.
TEST(raster_png_damage_is_found_without_a_decoder) {
  CHECK(inspect_raster(Raster::Png, png));
  const auto extra = png.find("pHYs"), after = extra + 4 + 9 + 4;
  for (size_t i = 0; i < png.size(); ++i)
    for (int bit = 0; bit < 8 && (i < extra || i >= after); ++bit) {
      auto bad = png;
      bad[i] = static_cast<char>(bad[i] ^ (1 << bit));
      CHECK(!inspect_raster(Raster::Png, bad));
    }
  auto density = png;  // only says how large to print it: the picture is whole
  density[extra + 4] = 1;
  CHECK(inspect_raster(Raster::Png, density));
  // Checksums that fit, around data that is no zlib stream; "no pixels" and its CRC.
  const auto data = png.find("IDAT") - 4;
  const auto end = png.find("IEND") - 4;
  const std::string text("\0\0\0\x09IDATno pixels\x8c\x34\xfd\x86", 21);
  CHECK(!inspect_raster(Raster::Png, png.substr(0, data) + text + png.substr(end)));
}

TEST(raster_sizes_and_truncated_inputs) {
  auto a = inspect_raster(Raster::Png, png);
  auto b = inspect_raster(Raster::Jpeg, jpeg);
  CHECK(a && a->width == 2 && a->height == 2);
  CHECK(b && b->width == 16 && b->height == 8);
  CHECK(!inspect_raster(Raster::Png, jpeg));
  CHECK(!inspect_raster(Raster::Jpeg, png));
  for (size_t n = 0; n < png.size(); ++n) CHECK(!inspect_raster(Raster::Png, std::span(png).first(n)));
  for (size_t n = 0; n < jpeg.size(); ++n) CHECK(!inspect_raster(Raster::Jpeg, std::span(jpeg).first(n)));
  auto bad = png;
  bad[19] = 0;
  CHECK(!inspect_raster(Raster::Png, bad));
  bad = jpeg;
  bad[4] = bad[5] = '\xff';
  CHECK(!inspect_raster(Raster::Jpeg, bad));
  bad = jpeg;
  auto frame = bad.find("\xff\xc0");
  CHECK(frame != std::string::npos);
  if (frame == std::string::npos) return;
  bad[frame + 1] = '\xc2';
  auto progressive = inspect_raster(Raster::Jpeg, bad);
  CHECK(progressive && progressive->width == 16 && progressive->height == 8);
  bad[frame + 6] = 0;
  CHECK(!inspect_raster(Raster::Jpeg, bad));
}
#ifdef _WIN32
TEST(raster_windows_real_document_and_pixels) {
  auto u = mt::fixtures.root().u8string();
  std::string root(u.begin(), u.end());
  auto path = root + "/我的 笔记.md";
  CHECK(platform::write_file(root + "/图 片.PNG", png));
  CHECK(platform::write_file(root + "/红.jpg", jpeg));
  CHECK(platform::write_file(root + "/wrong.jpg", png));
  CHECK(platform::write_file(root + "/多次.jpeg", multi));
  auto corrupt = png;
  auto idat = corrupt.find("IDAT");
  CHECK(idat != std::string::npos);
  if (idat == std::string::npos) return;
  corrupt[idat + 4] = 0;
  CHECK(!inspect_raster(Raster::Png, corrupt));
  CHECK(platform::write_file(root + "/bad.png", corrupt));
  auto huge = png;
  huge[18] = 0x30;
  huge.replace(29, 4, "\x5a\xdc\x46\x38");  // its checksum
  CHECK(platform::write_file(root + "/large.png", huge));
  const std::string raw =
      "![图](图%20片.PNG) ![红](红.jpg) ![缺](missing.png) ![损](bad.png) "
      "![错](wrong.jpg) ![大](large.png) ![网](https://example.org/img.png) ![越界](../图.png) "
      "![渐进](多次.jpeg)";
  CHECK(platform::write_file(path, raw));
  auto file = platform::open_file_source(path);
  CHECK(file);
  if (!file) return;
  std::atomic_bool stop{false};
  auto r = parse(*file, stop);
  auto& d = r.document;
  auto nodes = d.nodes;
  std::vector<size_t> indexes;
  for (size_t i = 0; i < nodes.size(); ++i)
    if (nodes[i].kind == Kind::Image) indexes.push_back(i);
  CHECK_EQ(indexes.size(), 9);
  if (indexes.size() != 9) return;
  std::thread worker([&] {
    auto load = [&](size_t i, ImageLimits budget = {}) {
      return win32::load_local_image(d, indexes[i], path, stop, budget);
    };
    CHECK(win32::load_local_image(d, indexes[0], {}, stop) == std::unexpected(E::NoDirectory));
    CHECK(load(2) == std::unexpected(E::Unavailable));
    CHECK(load(3) == std::unexpected(E::Corrupt));
    CHECK(load(4) == std::unexpected(E::Corrupt));
    CHECK(load(5) == std::unexpected(E::Limit));
    CHECK(!load(6) && !load(7));
    CHECK(load(0, {.pixels = 3}) == std::unexpected(E::Limit));
    stop = true;
    CHECK(load(0) == std::unexpected(E::Cancelled));
    stop = false;
    auto a = load(0);
    CHECK(a && a->size.width == 2 && a->size.height == 2 &&
          a->bgra == std::vector<uint32_t>({0xffff0000, 0x80008000, 0, 0xff0000ff}));
    auto progressive = load(8);
    CHECK(progressive && progressive->size.width == 32 && progressive->size.height == 16 &&
          progressive->bgra.size() == 512);
    if (progressive)
      for (size_t i = 0; i < progressive->bgra.size(); ++i) {
        auto c = progressive->bgra[i];
        auto red = (c >> 16) & 255, green = (c >> 8) & 255;
        CHECK((c >> 24) == 255 && (c & 255) >= 245);
        CHECK(i % 32 < 16 ? red <= 10 && green >= 245 : red >= 245 && green <= 10);
      }
    auto b = load(1);
    CHECK(b && b->size.width == 16 && b->size.height == 8 && b->bgra.size() == 128);
    if (b)
      for (auto pixel : b->bgra)
        CHECK((pixel >> 24) == 255 && ((pixel >> 16) & 255) >= 245 && ((pixel >> 8) & 255) <= 10 &&
              (pixel & 255) <= 10);
  });
  worker.join();
  CHECK_EQ(d.bytes, raw);
  CHECK_EQ(d.nodes, nodes);
}

TEST(clipboard_bitmap_keeps_its_colours_and_rows) {
  // Red, green | blue, grey | white, black: neither order of rows nor of channels can hide.
  const uint32_t pixels[] = {0x00ff0000, 0x0000ff00, 0x000000ff, 0x00102030, 0x00ffffff, 0};
  BITMAPINFO info{};
  info.bmiHeader = {sizeof(BITMAPINFOHEADER), 2, -3, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
  void* bits = nullptr;
  const HBITMAP bitmap = ::CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
  CHECK(bitmap != nullptr);
  if (!bitmap) return;
  std::copy(std::begin(pixels), std::end(pixels), static_cast<uint32_t*>(bits));
  const auto png = win32::encode_png(bitmap);
  ::DeleteObject(bitmap);
  CHECK(png.has_value());
  if (!png) return;
  std::vector<uint32_t> out(6);
  CHECK(win32::decode_picture(Raster::Png, *png, {2, 3}, out));
  for (size_t i = 0; i < 6; ++i) CHECK_EQ(out[i], pixels[i] | 0xff000000);
  auto torn = *png;
  torn[torn.find("IDAT") + 4] = '\xff';  // the head of the compressed data; what the system's decoder says to it differs
  CHECK(!inspect_raster(Raster::Png, torn));
  CHECK(win32::sound_picture(*png) && !win32::sound_picture(torn) && !win32::sound_picture("MKD"));
  std::string jpeg(jpeg_bytes, sizeof jpeg_bytes - 1);
  CHECK(win32::sound_picture(jpeg));
  // Its frame alone: sound to the framing check, but there are no tables to decode with.
  const std::string hollow("\xff\xd8\xff\xc0\0\x0b\x08\0\x02\0\x03\x01\x01\x11\0\xff\xda\0\x08\x01\x01\0\0\x3f\0\x12\xff\xd9", 28);
  CHECK(inspect_raster(Raster::Jpeg, hollow).has_value() && !win32::sound_picture(hollow));
}
#endif
