// One research/results.tsv row (spec MKD-68): every column named, validated, written at once.
#pragma once
#include <array>
#include <expected>
#include <map>
#include <string>
#include <string_view>

namespace markdow::bench {

inline constexpr std::array<std::string_view, 27> kResultColumns = {
    "date",    "experiment", "commit", "impl",   "dataset", "dataset_hash", "trace",
    "trace_hash", "seed",    "rep",    "os",     "isa",     "cpu",          "compiler",
    "flags",   "cache",      "open_ms", "ops",   "p50_ns",  "p95_ns",       "p99_ns",
    "max_ns",  "peak_rss_kib", "peak_working_set_kib", "private_usage_kib", "correct", "note"};

// Column names joined by '\t', no trailing newline.
std::string result_header();

// values must hold exactly the columns of kResultColumns. Returns the '\t'-joined row (no newline),
// or "<column>: <reason>" for the first offending column.
std::expected<std::string, std::string> format_result_row(const std::map<std::string, std::string>& values);

}  // namespace markdow::bench
