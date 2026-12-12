#include "editor/line_text.hpp"

namespace markdow {

// RED stub (MKD-50 part 1).
uint32_t LineText::unit_of(uint64_t) const { return 0; }
LineText decode_line(std::string_view) { return {}; }
std::string encode_utf8(std::u16string_view) { return {}; }

}  // namespace markdow
