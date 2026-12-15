#pragma once

#include <expected>

#include "markdown/parser.hpp"

namespace markdow::md {
inline constexpr unsigned resource_policy_version = 1;
enum class ResourceError {
  Inactive,
  InvalidTarget,
  Blocked,
  NoDirectory,
  OutsideRoot,
  Unavailable,
  Corrupt,
  Limit,
  Cancelled,
  TimedOut,
  NoMemory
};
enum class LinkAction { Display, Activate };
enum class LinkKind { Web, Fragment, Markdown };
struct Navigation {
  LinkKind kind;
  std::string destination;  // Web URI, or normalized relative UTF-8 path for the constrained internal reader.
  std::string anchor;
};

// The UI must verify the document revision and a user gesture before requesting Activate.
// Never give a Markdown path to the OS launcher or concatenate it into an unchecked path.
using LinkResult = std::expected<Navigation, ResourceError>;
LinkResult resolve_link(const Document&, size_t index, LinkAction action, bool has_directory);

enum class Raster { Png, Jpeg };
struct Extent {
  uint32_t width, height;
};
struct Picture {
  Extent size;
  std::vector<uint32_t> bgra;  // Top-down, premultiplied alpha.
};
struct ImageLimits {
  uint32_t bytes = 8u << 20, side = 8192, pixels = 8u << 20, memory = 40u << 20, millis = 2000;
};

// Bound to the current document's directory. Open the verified regular file itself, refusing links,
// reparse points and uncertain containment. Never fall back to networking or the process directory.
// The decoder only sees in-memory bytes. Report actual dimensions, then fill the exact output span.
// No borrowed input or output may be retained. All methods run on the same background worker.
struct ImageAdapter {
  virtual ~ImageAdapter() = default;
  virtual uint64_t now_ms() const = 0;
  virtual std::expected<std::shared_ptr<const ByteSource>, ResourceError> open_local(
      std::string_view relative) = 0;
  virtual std::expected<Extent, ResourceError> inspect(Raster, std::span<const char> bytes) = 0;
  virtual std::expected<size_t, ResourceError> decode(Raster, std::span<const char> bytes, Extent expected,
                                                      std::span<uint32_t> output) = 0;
};
using ImageResult = std::expected<Picture, ResourceError>;
// Null adapter for unsaved documents. Errors yield no pixels. Use the image label as fallback.
ImageResult load_image(const Document&, size_t index, ImageAdapter*, const std::atomic_bool& stop,
                       ImageLimits limits = {});
}  // namespace markdow::md
