#include "markdown/resources.hpp"

#include <algorithm>
#include "buffer/utf8.hpp"

namespace markdow::md {
namespace {
using E = ResourceError;
using View = std::string_view;

bool control(unsigned char c) { return c < 32 || c == 127; }

View target(const Document& doc, size_t index, Kind kind) {
  if (index >= doc.nodes.size()) throw E::InvalidTarget;
  const auto& n = doc.nodes[index];
  if (n.kind != kind || n.source.begin > n.content.begin || n.content.begin > n.content.end ||
      n.content.end >= n.target.begin || n.target.begin >= n.target.end || n.target.end > n.source.end ||
      n.source.end > doc.bytes.size())
    throw E::InvalidTarget;
  auto raw = doc.text(n.target);
  if (raw.size() > 4096 || !is_valid_utf8(raw) || std::ranges::any_of(raw, control)) throw E::InvalidTarget;
  return raw;
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
bool matches(View text, View ascii) { return std::ranges::equal(text, ascii, {}, lower); }
bool digit(char c) { return c >= '0' && c <= '9'; }
int hex(char c) {
  if (digit(c)) return c - '0';
  if (lower(c) >= 'a' && lower(c) <= 'f') return lower(c) - 'a' + 10;
  throw E::InvalidTarget;
}

std::string unescape(View text) {
  std::string result;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '%') {
      if (i + 2 >= text.size()) throw E::InvalidTarget;
      c = static_cast<char>(hex(text[i + 1]) * 16 + hex(text[i + 2]));
      if (control(c)) throw E::InvalidTarget;
      i += 2;
    } else if (c == '\\' && i + 1 < text.size() && (text[i + 1] == '(' || text[i + 1] == ')')) {
      c = text[++i];
    }
    result += c;
  }
  if (!is_valid_utf8(result)) throw E::InvalidTarget;
  // In valid UTF-8, C1 controls are exactly C2 80 through C2 9F.
  for (size_t i = 1; i < result.size(); ++i)
    if (result[i - 1] == '\xc2' && static_cast<unsigned char>(result[i]) <= 0x9f) throw E::InvalidTarget;
  return result;
}

void check_web(View raw, size_t prefix) {
  if (raw.find_first_of(" \\<>\"") != View::npos) throw E::Blocked;
  // Unicode White_Space outside ASCII and the controls checked by unescape().
  for (View space :
       {"\u00a0", "\u1680", "\u2000", "\u2001", "\u2002", "\u2003", "\u2004", "\u2005", "\u2006", "\u2007",
        "\u2008", "\u2009", "\u200a", "\u2028", "\u2029", "\u202f", "\u205f", "\u3000"})
    if (raw.contains(space)) throw E::Blocked;
  // Bidirectional controls can make the confirmed address read differently from the one that opens.
  for (View control : {"\u061c", "\u200e", "\u200f", "\u202a", "\u202b", "\u202c", "\u202d", "\u202e",
                       "\u2066", "\u2067", "\u2068", "\u2069"})
    if (raw.contains(control)) throw E::Blocked;
  auto rest = raw.substr(prefix);
  auto authority = rest.substr(0, rest.find_first_of("/?#"));
  auto colon = authority.find(':');
  if (colon != View::npos) {
    unsigned port = 0;
    for (char c : authority.substr(colon + 1)) {
      if (!digit(c)) throw E::Blocked;
      port = 10 * port + (c - '0');
      if (port > 65535) throw E::Blocked;
    }
    if (!port) throw E::Blocked;
  }
  auto host = authority.substr(0, colon);
  if (host.size() > 253) throw E::Blocked;
  for (;;) {
    auto dot = host.find('.');
    auto label = host.substr(0, dot);
    if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-') throw E::Blocked;
    for (char c : label)
      if (c != '-' && !digit(c) && !(lower(c) >= 'a' && lower(c) <= 'z')) throw E::Blocked;
    if (dot == View::npos) break;
    host.remove_prefix(dot + 1);
  }
  // Validate escapes only. Decoding a reserved character could change the URI.
  if (unescape(rest.substr(authority.size())).contains('\\')) throw E::Blocked;
}

bool device(View name) {
  auto stem = name.substr(0, name.find('.'));
  while (stem.ends_with(' ')) stem.remove_suffix(1);
  if (matches(stem, "con") || matches(stem, "prn") || matches(stem, "aux") || matches(stem, "nul"))
    return true;
  if (!matches(stem.substr(0, 3), "com") && !matches(stem.substr(0, 3), "lpt")) return false;
  auto n = stem.substr(3);
  return (n.size() == 1 && n[0] >= '1' && n[0] <= '9') || n == "¹" || n == "²" || n == "³";
}

std::string local_path(View path) {
  std::string result;
  unsigned count = 0;
  for (;;) {
    if (++count > 64) throw E::Limit;
    auto slash = path.find('/');
    auto part = unescape(path.substr(0, slash));
    if (part.empty() || part.find_first_of("/\\%:*?\"<>|") != View::npos) throw E::Blocked;
    if (part == "." || part == "..") {
      if (slash == View::npos) throw E::Blocked;
      if (part == "..") {
        if (result.empty()) throw E::OutsideRoot;
        auto end = result.rfind('/');
        result.resize(end == std::string::npos ? 0 : end);
      }
    } else {
      if (part.ends_with(' ') || part.ends_with('.') || device(part)) throw E::Blocked;
      if (!result.empty()) result += '/';
      result += part;
    }
    if (slash == View::npos) return result;
    path.remove_prefix(slash + 1);
  }
}

View extension(View path) {
  auto dot = path.rfind('.');
  return dot == View::npos ? View{} : path.substr(dot);
}

Raster format_for(View ext) {
  if (matches(ext, ".png")) return Raster::Png;
  if (matches(ext, ".jpg") || matches(ext, ".jpeg")) return Raster::Jpeg;
  throw E::Blocked;
}
}  // namespace

LinkResult resolve_link(const Document& doc, size_t index, LinkAction action, bool has_directory) try {
  if (action != LinkAction::Activate) return std::unexpected(E::Inactive);
  auto raw = target(doc, index, Kind::Link);
  for (View scheme : {"https://", "http://"}) {
    if (matches(raw.substr(0, scheme.size()), scheme)) {
      check_web(raw, scheme.size());
      return Navigation{LinkKind::Web, std::string(raw), {}};
    }
  }
  auto hash = raw.find('#');
  auto anchor = hash == View::npos ? std::string{} : unescape(raw.substr(hash + 1));
  if (hash == 0) {
    if (anchor.empty()) throw E::InvalidTarget;
    return Navigation{LinkKind::Fragment, {}, std::move(anchor)};
  }
  auto path = local_path(raw.substr(0, hash));
  auto ext = extension(path);
  if (!matches(ext, ".md") && !matches(ext, ".markdown")) throw E::Blocked;
  if (!has_directory) throw E::NoDirectory;
  return Navigation{LinkKind::Markdown, std::move(path), std::move(anchor)};
} catch (E e) {
  return std::unexpected(e);
} catch (const std::bad_alloc&) {
  return std::unexpected(E::NoMemory);
}

ImageResult load_image(const Document& doc, size_t index, ImageAdapter* adapter, const std::atomic_bool& stop,
                       ImageLimits limits) try {
  auto raw = target(doc, index, Kind::Image);
  if (raw.find('#') != View::npos) throw E::Blocked;
  auto path = local_path(raw);
  auto type = format_for(extension(path));
  if (!adapter) throw E::NoDirectory;
  if (stop.load()) throw E::Cancelled;

  constexpr ImageLimits cap{};
  const auto start = adapter->now_ms();
  auto check = [&] {
    if (stop.load()) throw E::Cancelled;
    if (adapter->now_ms() - start >= std::min(limits.millis, cap.millis)) throw E::TimedOut;
  };
  check();
  auto file = adapter->open_local(path);
  check();
  if (!file) throw file.error();
  if (!*file) throw E::Unavailable;
  auto bytes = (*file)->size();
  check();
  if (!bytes) throw E::Corrupt;
  auto memory = std::min(limits.memory, cap.memory);
  if (bytes > std::min({limits.bytes, cap.bytes, memory})) throw E::Limit;
  std::vector<char> data(bytes);
  for (size_t offset = 0; offset < data.size(); offset += 65536) {
    check();
    auto chunk = std::span(data).subspan(offset, std::min<size_t>(65536, data.size() - offset));
    if (!(*file)->read_at(offset, chunk)) throw E::Unavailable;
  }
  check();
  View signature = type == Raster::Png ? "\x89PNG\r\n\x1a\n" : "\xff\xd8\xff";
  if (!View(data.data(), data.size()).starts_with(signature)) throw E::Corrupt;
  auto extent = adapter->inspect(type, data);
  check();
  if (!extent) throw extent.error();
  auto [width, height] = *extent;
  if (!width || !height) throw E::Corrupt;
  if (std::max(width, height) > std::min(limits.side, cap.side)) throw E::Limit;
  auto pixels = uint64_t(width) * height;
  if (pixels > std::min(limits.pixels, cap.pixels) || bytes + pixels * sizeof(uint32_t) > memory)
    throw E::Limit;

  Picture result{*extent, std::vector<uint32_t>(pixels)};
  check();
  auto written = adapter->decode(type, data, *extent, result.bgra);
  check();
  if (!written) throw written.error();
  if (*written != pixels) throw E::Corrupt;
  return result;
} catch (E e) {
  return std::unexpected(e);
} catch (const std::bad_alloc&) {
  return std::unexpected(E::NoMemory);
}
}  // namespace markdow::md
