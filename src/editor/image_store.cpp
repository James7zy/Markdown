#include "editor/image_store.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <optional>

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
  if (slash == document.npos || !native(document).is_absolute()) return failed(StoreError::Directory);
  const std::string directory = document.substr(0, slash + 1) + "assets";
  std::error_code ignored;
  const bool fresh = !std::filesystem::exists(native(directory), ignored);
  if (!platform::make_dirs(directory)) return failed(StoreError::Directory);
  const auto clean_up = [&] {
    if (fresh) std::filesystem::remove(native(directory), ignored);  // only while it is empty
  };

  std::string stem(name);
  for (char& c : stem)
    if (static_cast<unsigned char>(c) < 32 || c == 127 || std::strchr("\\/%:*?\"<>|", c)) c = '_';
  if (stem.empty() || !acceptable("assets/" + stem + extension)) stem = "image";

  for (int n = 1; n <= 1000; ++n) {
    const std::string relative = "assets/" + stem + (n > 1 ? "-" + std::to_string(n) : "") + extension;
    const std::string path = document.substr(0, slash + 1) + relative;
    const auto saved = platform::save_file(path, bytes.size(), [&](uint64_t at, std::span<char> out) {
      std::ranges::copy(bytes.subspan(at, out.size()), out.begin());
      return true;
    }, platform::FileVersion{platform::FileState::Missing});
    if (saved.error == platform::SaveError::Conflict) {
      if (platform::file_version(path).state != platform::FileState::Missing) continue;  // the name is taken
      clean_up();
      return failed(StoreError::Write, saved.detail);
    }
    if (saved.error != platform::SaveError::None) {
      clean_up();
      return failed(StoreError::Write, saved.detail);
    }
    bool readable = false;
    if (const auto file = platform::open_document_resource(document, relative)) readable = holds(*file, bytes);
    if (readable) return relative;
    std::filesystem::remove(native(path), ignored);  // the file that was just written, and no other
    clean_up();
    return failed(StoreError::Unreadable);
  }
  clean_up();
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
