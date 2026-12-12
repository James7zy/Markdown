#include "buffer/result_row.hpp"

#include <algorithm>

namespace markdow::bench {
namespace {

bool is_memory_column(std::string_view c) {
  return c == "peak_rss_kib" || c == "peak_working_set_kib" || c == "private_usage_kib";
}

bool is_positive_integer(std::string_view v) {
  return !v.empty() && v.front() != '0' && std::all_of(v.begin(), v.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
}

}  // namespace

std::string result_header() {
  std::string h;
  for (std::string_view c : kResultColumns) {
    if (!h.empty()) h += '\t';
    h += c;
  }
  return h;
}

std::expected<std::string, std::string> format_result_row(const std::map<std::string, std::string>& values) {
  for (const auto& [name, value] : values)
    if (std::find(kResultColumns.begin(), kResultColumns.end(), name) == kResultColumns.end())
      return std::unexpected(name + ": unknown column");
  std::string row;
  bool measured = false;
  for (std::string_view c : kResultColumns) {
    const std::string name(c);
    const auto it = values.find(name);
    if (it == values.end()) return std::unexpected(name + ": missing");
    const std::string& v = it->second;
    if (v.find_first_of("\t\n\r") != std::string::npos) return std::unexpected(name + ": contains a tab or newline");
    if (v.empty() && c != "note") return std::unexpected(name + ": empty");
    if (is_memory_column(c)) {
      if (v != "na" && !is_positive_integer(v)) return std::unexpected(name + ": not a positive integer or na");
      measured |= v != "na";
    }
    if (c != kResultColumns.front()) row += '\t';
    row += v;
  }
  if (!measured) return std::unexpected("peak_rss_kib: no memory column was measured on this platform");
  return row;
}

}  // namespace markdow::bench
