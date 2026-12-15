#pragma once
#include "buffer/byte_source.hpp"
#include "buffer/utf8.hpp"

namespace markdow {

enum class TextInputError { None, UnsupportedEncoding, Binary, InvalidUtf8, ReadFailed };

struct TextInputResult {
  TextInputError error = TextInputError::None;
  uint64_t offset = 0;
  bool utf8_bom = false;
  bool first_break_crlf = false;
};

// Feed consecutive blocks until failure or EOF. Include at least four bytes in the first
// block unless it is the entire file, so encoding signatures are unambiguous.
class TextInspector {
 public:
  TextInputResult accept(std::string_view bytes, bool last);
  uint64_t complete_bytes() const { return utf8_.complete() ? offset_ : start_; }

 private:
  Utf8Validator utf8_;
  TextInputResult result_;
  uint64_t offset_ = 0, start_ = 0;
  bool seen_lf_ = false, previous_cr_ = false;
};

TextInputResult inspect_text(const ByteSource& src);

}  // namespace markdow
