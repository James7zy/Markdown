#pragma once
#include "buffer/byte_source.hpp"

namespace markdow {

enum class TextInputError { None, UnsupportedEncoding, Binary, InvalidUtf8, ReadFailed };

struct TextInputResult {
  TextInputError error = TextInputError::None;
  uint64_t offset = 0;
  bool utf8_bom = false;
  bool first_break_crlf = false;
};

TextInputResult inspect_text(const ByteSource& src);

}  // namespace markdow
