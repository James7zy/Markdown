#include "markdown/parser.hpp"
namespace markdow::md {
Result parse(const ByteSource&, const std::atomic_bool&, Limits) { return {Error::ReadFailed}; }
}  // namespace markdow::md
