#include "buffer/result_row.hpp"

namespace markdow::bench {

std::string result_header() { return {}; }

std::expected<std::string, std::string> format_result_row(const std::map<std::string, std::string>&) {
  return std::unexpected("unimplemented");
}

}  // namespace markdow::bench
