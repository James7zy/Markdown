#include "editor/image_store.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <random>

#include "markdown/raster.hpp"
#include "platform/platform.hpp"

namespace markdow {
namespace {

std::filesystem::path native(const std::string& utf8) {
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

// Asks the parser and the resource policy themselves: without a directory nothing but the path is judged.
bool acceptable(const std::string& relative) {
  const std::atomic_bool stop{false};
  const auto parsed = md::parse(*memory_source(image_link("", relative)), stop);
  if (!parsed) return false;
  for (size_t i = 0; i < parsed.document.nodes.size(); ++i)
    if (parsed.document.nodes[i].kind == md::Kind::Image)
      return md::load_image(parsed.document, i, nullptr, stop) == std::unexpected(md::ResourceError::NoDirectory);
  return false;
}

bool holds(const ByteSource& file, std::span<const char> bytes) {
  if (file.size() != bytes.size()) return false;
  std::string got(bytes.size(), '\0');
  return file.read_at(0, got) && std::ranges::equal(got, bytes);
}

platform::SaveResult create(const std::string& path, std::span<const char> bytes) {
  return platform::save_file(path, bytes.size(), [&](uint64_t at, std::span<char> out) {
    std::ranges::copy(bytes.subspan(at, out.size()), out.begin());
    return true;
  }, platform::FileVersion{platform::FileState::Missing});
}

bool reads_back(const std::string& document, const std::string& relative, std::span<const char> bytes) {
  const auto file = platform::open_document_resource(document, relative);
  return file && holds(*file, bytes);
}

}  // namespace

std::expected<std::string, StoreFailure> store_image(std::string_view absolute_document, std::string_view name,
                                                     std::span<const char> bytes) {
  const auto failed = [](StoreError e, std::string detail = {}) { return std::unexpected(StoreFailure{e, std::move(detail)}); };
  constexpr md::ImageLimits limits{};
  if (bytes.size() > limits.bytes) return failed(StoreError::Limit);
  std::string extension = ".png";
  auto size = md::inspect_raster(md::Raster::Png, bytes);
  if (!size) {
    extension = ".jpg";
    size = md::inspect_raster(md::Raster::Jpeg, bytes);
  }
  if (!size) return failed(StoreError::Format);
  if (size->width > limits.side || size->height > limits.side || uint64_t(size->width) * size->height > limits.pixels)
    return failed(StoreError::Limit);

  const std::string document(absolute_document);
  const auto slash = document.find_last_of("/\\");
  if (slash == document.npos || !native(document).is_absolute()) return failed(StoreError::Unreadable);
  const std::string directory = document.substr(0, slash + 1);
  const auto assets = platform::file_version(directory + "assets").state;
  // Missing also says that the document's directory is there: that one is never brought back.
  if (assets == platform::FileState::Present ||
      (assets == platform::FileState::Missing && !platform::make_dirs(directory + "assets")))
    return failed(StoreError::Directory);

  // Can the reading mode see this place? A file under a name that only this call knows tells, and may be deleted.
  // The picture itself may not: once it has its name, it can already be the user's or another program's.
  std::random_device random;
  const std::string probe = "assets/.markdow-" + std::to_string(random()) + "-" + std::to_string(random()) + ".tmp";
  const std::string_view mark = "markdow";
  if (const auto saved = create(directory + probe, mark); saved.error == platform::SaveError::Conflict)
    return failed(StoreError::Directory);
  else if (saved.error != platform::SaveError::None)
    return failed(StoreError::Write, saved.detail);
  const bool readable = reads_back(document, probe, mark);
  platform::remove_file(directory + probe);
  if (!readable) return failed(StoreError::Unreadable);

  std::string stem(name);
  for (char& c : stem)
    if (static_cast<unsigned char>(c) < 32 || c == 127 || std::strchr("\\/%:*?\"<>|", c)) c = '_';
  if (stem.size() > 180) {  // bytes; the file systems take 255 with the number, the extension and a temporary suffix
    size_t end = 180;
    while (end && (static_cast<unsigned char>(stem[end]) & 0xc0) == 0x80) --end;
    stem.resize(end);
  }
  if (stem.empty() || !acceptable("assets/" + stem + extension)) stem = "image";

  for (int n = 1; n <= 1000; ++n) {
    const std::string relative = "assets/" + stem + (n > 1 ? "-" + std::to_string(n) : "") + extension;
    const auto saved = create(directory + relative, bytes);
    if (saved.error == platform::SaveError::Conflict) continue;  // the name is taken
    if (saved.error != platform::SaveError::None) return failed(StoreError::Write, saved.detail);
    if (!reads_back(document, relative, bytes)) return failed(StoreError::Kept, relative);
    return relative;
  }
  return failed(StoreError::Write);
}

std::string image_link(std::string_view alt, std::string_view relative) {
  std::string link = "![";
  for (char c : alt) {
    if (std::strchr("\\[]`*_~<>&!$", c)) link += '\\';
    link += c;
  }
  link += "](";
  for (char c : relative) {
    const auto u = static_cast<unsigned char>(c);
    if (u >= 128 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c && std::strchr("/-._~", c))) {
      link += c;
    } else {
      constexpr char digits[] = "0123456789ABCDEF";
      link += {'%', digits[u >> 4], digits[u & 15]};
    }
  }
  return link + ")";
}

}  // namespace markdow
