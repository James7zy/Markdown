// Spec MKD-68 C1-C5: validated results.tsv rows and platform memory fields.
#include <algorithm>

#include "buffer/result_row.hpp"
#include "platform/platform.hpp"
#include "test.hpp"

using namespace markdow;
using namespace markdow::bench;

namespace {
std::map<std::string, std::string> full_row() {
  std::map<std::string, std::string> v;
  for (std::string_view c : kResultColumns) v[std::string(c)] = "x";
  v["peak_rss_kib"] = "9168";
  v["peak_working_set_kib"] = "na";
  v["private_usage_kib"] = "na";
  v["note"] = "";
  return v;
}
bool error_names(const std::expected<std::string, std::string>& r, std::string_view column) {
  return !r && r.error().starts_with(std::string(column) + ":");
}
}  // namespace

TEST(result_header_lists_platform_memory_columns) {
  const std::string h = result_header();
  CHECK(h.find("\tpeak_rss_kib\tpeak_working_set_kib\tprivate_usage_kib\t") != std::string::npos);
  CHECK(h.starts_with("date\t"));
  CHECK(h.ends_with("\tnote"));
}

TEST(result_row_formats_in_column_order) {
  auto v = full_row();
  v["date"] = "D";
  v["note"] = "N";
  const auto r = format_result_row(v);
  CHECK(r.has_value());
  if (!r) return;
  CHECK(r->starts_with("D\tx\t"));
  CHECK(r->ends_with("\t9168\tna\tna\tx\tN"));
  CHECK_EQ(std::count(r->begin(), r->end(), '\t'), static_cast<long>(kResultColumns.size() - 1));
}

TEST(result_row_rejects_empty_required) {
  auto v = full_row();
  v["cpu"] = "";
  CHECK(error_names(format_result_row(v), "cpu"));
}

TEST(result_row_allows_empty_note) {
  const auto r = format_result_row(full_row());
  CHECK(r.has_value());
  if (r) CHECK(r->ends_with("\tx\t"));  // correct="x", empty note keeps its tab
}

TEST(result_row_rejects_missing_column) {
  auto v = full_row();
  v.erase("trace_hash");
  CHECK(error_names(format_result_row(v), "trace_hash"));
}

TEST(result_row_rejects_unknown_column) {
  auto v = full_row();
  v["bogus"] = "1";
  CHECK(error_names(format_result_row(v), "bogus"));
}

TEST(result_row_rejects_tab_or_newline) {
  for (const char* bad : {"a\tb", "a\nb", "a\rb"}) {
    auto v = full_row();
    v["os"] = bad;
    CHECK(error_names(format_result_row(v), "os"));
  }
  auto v = full_row();
  v["note"] = "x\ty";
  CHECK(error_names(format_result_row(v), "note"));
}

TEST(result_row_memory_number_or_na) {
  for (const char* bad : {"abc", "0", "-5", "12k", ""}) {
    auto v = full_row();
    v["peak_rss_kib"] = bad;
    CHECK(error_names(format_result_row(v), "peak_rss_kib"));
  }
  auto v = full_row();
  v["peak_rss_kib"] = "na";
  v["private_usage_kib"] = "4096";
  CHECK(format_result_row(v).has_value());
}

TEST(result_row_needs_one_memory_measurement) {
  auto v = full_row();
  v["peak_rss_kib"] = "na";
  const auto r = format_result_row(v);
  CHECK(!r.has_value());
}

#ifdef _WIN32
// Spec MKD-47 / MKD-69: Windows fills PeakWorkingSetSize and PrivateUsage, never peak RSS.
TEST(memory_stats_win32) {
  const platform::MemoryStats m = platform::memory_stats();
  CHECK(!m.peak_rss_kib.has_value());
  CHECK(m.peak_working_set_kib.has_value() && *m.peak_working_set_kib > 0);
  CHECK(m.private_usage_kib.has_value() && *m.private_usage_kib > 0);
}
#else
TEST(memory_stats_posix) {
  const platform::MemoryStats m = platform::memory_stats();
  CHECK(m.peak_rss_kib.has_value() && *m.peak_rss_kib > 0);
  CHECK(!m.peak_working_set_kib.has_value());
  CHECK(!m.private_usage_kib.has_value());
}
#endif

TEST(platform_reports_os_and_cpu) {
  CHECK(!platform::os_name().empty());
  CHECK(!platform::cpu_name().empty());
}
