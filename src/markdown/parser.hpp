#pragma once

#include <atomic>
#include <string_view>
#include <vector>

#include "buffer/byte_source.hpp"

namespace markdow::md {
inline constexpr unsigned format_version = 1;

enum class Kind {
  Heading,
  Rule,
  Paragraph,
  Quote,
  BulletList,
  OrderedList,
  Item,
  Task,
  CodeBlock,
  CodeLine,
  Table,
  Header,
  Row,
  Cell,
  Text,
  SoftBreak,
  HardBreak,
  Code,
  Emphasis,
  Strong,
  Strike,
  Link,
  Image,
  Mark  // Markup in source_runs() only; never a node.
};
enum class Alignment : uint32_t { Default, Left, Center, Right };

struct Span {
  uint32_t begin = 0, end = 0;
  bool operator==(const Span&) const = default;
};

// Preorder. The immediate children of i start at i+1 and advance by next until nodes[i].next.
// source includes markup. Render leaves using content, never a whole container's source.
// target is the raw link/image destination or fence info. No unescaping or I/O here.
struct Node {
  Kind kind;
  Span source, content, target{};
  uint32_t next = 0;
  uint32_t value = 0;  // Heading level, ordered start, checked task, table width or cell Alignment.
  bool operator==(const Node&) const = default;
};

struct Document {
  std::string bytes;
  std::vector<Node> nodes;
  std::string_view text(Span span) const& {
    return std::string_view(bytes).substr(span.begin, span.end - span.begin);
  }
  std::string_view text(Span) const&& = delete;
};

enum class Error { None, ReadFailed, InvalidText, Limit, Cancelled, NoMemory };
struct Result {
  Error error;
  Document document{};
  explicit operator bool() const { return error == Error::None; }
};
struct Limits {
  uint32_t bytes = 8u << 20, lines = 1u << 18, nodes = 1u << 18, depth = 32, columns = 256;
  uint64_t work = 128ull << 20;
  bool extensions = true;
};
Result parse(const ByteSource& source, const std::atomic_bool& stop, Limits limits = {});
}  // namespace markdow::md
