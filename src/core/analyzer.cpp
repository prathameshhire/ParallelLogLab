#include "core/analyzer.hpp"

#include "core/log_parser.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <numeric>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace pll {
namespace {

constexpr std::size_t kDefaultTopK = 5;
constexpr std::size_t kEstimatedBytesPerLine = 64;
constexpr std::size_t kEndpointReserveCap = 8192;
constexpr std::size_t kIpReserveCap = 65536;
constexpr std::size_t kStatusReserve = 64;

std::size_t estimate_line_count_from_bytes(std::size_t input_bytes) {
  if (input_bytes == 0) {
    return 0;
  }
  return (input_bytes / kEstimatedBytesPerLine) + 1;
}

void reserve_stats_for_line_count(LocalStats& stats, std::size_t estimated_lines) {
  if (estimated_lines == 0) {
    return;
  }

  stats.latencies_ms.reserve(estimated_lines);
  stats.endpoint_counts.reserve(std::min(estimated_lines, kEndpointReserveCap));
  stats.ip_counts.reserve(std::min(estimated_lines, kIpReserveCap));
  stats.status_counts.reserve(kStatusReserve);
}

void reserve_stats_for_input(LocalStats& stats, std::size_t input_bytes) {
  reserve_stats_for_line_count(stats, estimate_line_count_from_bytes(input_bytes));
}

void increment_string_count(
    std::unordered_map<std::string, std::uint64_t>& counts,
    std::string_view key) {
  auto [it, inserted] = counts.try_emplace(std::string(key), std::uint64_t{1});
  if (!inserted) {
    ++it->second;
  }
}

void increment_int_count(std::unordered_map<int, std::uint64_t>& counts, int key) {
  auto [it, inserted] = counts.try_emplace(key, std::uint64_t{1});
  if (!inserted) {
    ++it->second;
  }
}

void record_entry(const ParsedLogLineView& entry, LocalStats& stats) {
  ++stats.valid_lines;
  if (entry.status >= 500) {
    ++stats.error_count;
  }
  increment_string_count(stats.endpoint_counts, entry.path);
  increment_string_count(stats.ip_counts, entry.ip);
  increment_int_count(stats.status_counts, entry.status);
  stats.latencies_ms.push_back(entry.latency_ms);
}

void analyze_line(std::string_view line, LocalStats& stats) {
  if (is_empty_log_line(line)) {
    return;
  }

  ++stats.total_lines_seen;
  ParsedLogLineView entry;
  if (parse_line_view(line, entry)) {
    record_entry(entry, stats);
    return;
  }

  ++stats.invalid_lines;
}

std::vector<std::pair<int, std::uint64_t>> sorted_status_counts(
    const std::unordered_map<int, std::uint64_t>& counts) {
  std::vector<std::pair<int, std::uint64_t>> sorted;
  sorted.reserve(counts.size());
  for (const auto& item : counts) {
    sorted.push_back(item);
  }
  std::sort(sorted.begin(), sorted.end(), [](const auto& lhs, const auto& rhs) {
    return lhs.first < rhs.first;
  });
  return sorted;
}

double average_latency(const std::vector<int>& latencies_ms) {
  if (latencies_ms.empty()) {
    return 0.0;
  }

  const std::uint64_t total =
      std::accumulate(latencies_ms.begin(), latencies_ms.end(), std::uint64_t{0});
  return static_cast<double>(total) / static_cast<double>(latencies_ms.size());
}

double throughput(std::size_t input_bytes, double elapsed_ms) {
  if (input_bytes == 0 || elapsed_ms <= 0.0) {
    return 0.0;
  }

  constexpr double bytes_per_mebibyte = 1024.0 * 1024.0;
  const double input_mb = static_cast<double>(input_bytes) / bytes_per_mebibyte;
  const double elapsed_seconds = elapsed_ms / 1000.0;
  return input_mb / elapsed_seconds;
}

int percentile_nearest_rank_from_sorted(const std::vector<int>& sorted, int percentile) {
  if (sorted.empty()) {
    return 0;
  }

  if (percentile < 0) {
    percentile = 0;
  } else if (percentile > 100) {
    percentile = 100;
  }

  const std::size_t rank =
      (static_cast<std::size_t>(percentile) * sorted.size() + 99) / 100;
  const std::size_t index = rank == 0 ? 0 : std::min(rank - 1, sorted.size() - 1);
  return sorted[index];
}

void merge_string_counts(
    std::unordered_map<std::string, std::uint64_t>& target,
    std::unordered_map<std::string, std::uint64_t>& source) {
  target.reserve(target.size() + source.size());
  for (auto& item : source) {
    auto existing = target.find(item.first);
    if (existing == target.end()) {
      target.emplace(std::move(item.first), item.second);
    } else {
      existing->second += item.second;
    }
  }
}

void merge_int_counts(
    std::unordered_map<int, std::uint64_t>& target,
    std::unordered_map<int, std::uint64_t>& source) {
  target.reserve(target.size() + source.size());
  for (auto& item : source) {
    auto existing = target.find(item.first);
    if (existing == target.end()) {
      target.emplace(item.first, item.second);
    } else {
      existing->second += item.second;
    }
  }
}

}  // namespace

std::vector<std::pair<std::string, std::uint64_t>> top_k(
    const std::unordered_map<std::string, std::uint64_t>& counts,
    std::size_t k) {
  if (k == 0 || counts.empty()) {
    return {};
  }

  std::vector<std::pair<std::string, std::uint64_t>> items;
  items.reserve(counts.size());
  for (const auto& item : counts) {
    items.push_back(item);
  }

  const auto better_count_then_key = [](const auto& lhs, const auto& rhs) {
    if (lhs.second != rhs.second) {
      return lhs.second > rhs.second;
    }
    return lhs.first < rhs.first;
  };

  if (items.size() > k) {
    std::partial_sort(
        items.begin(),
        items.begin() + static_cast<std::ptrdiff_t>(k),
        items.end(),
        better_count_then_key);
    items.resize(k);
  } else {
    std::sort(items.begin(), items.end(), better_count_then_key);
  }
  return items;
}

int percentile_nearest_rank(const std::vector<int>& values, int percentile) {
  if (values.empty()) {
    return 0;
  }

  if (percentile < 0) {
    percentile = 0;
  } else if (percentile > 100) {
    percentile = 100;
  }

  std::vector<int> sorted = values;
  std::sort(sorted.begin(), sorted.end());
  return percentile_nearest_rank_from_sorted(sorted, percentile);
}

void merge_local_stats(LocalStats& target, LocalStats&& source) {
  target.total_lines_seen += source.total_lines_seen;
  target.valid_lines += source.valid_lines;
  target.invalid_lines += source.invalid_lines;
  target.error_count += source.error_count;

  merge_string_counts(target.endpoint_counts, source.endpoint_counts);
  merge_string_counts(target.ip_counts, source.ip_counts);
  merge_int_counts(target.status_counts, source.status_counts);

  if (!source.latencies_ms.empty()) {
    target.latencies_ms.reserve(target.latencies_ms.size() + source.latencies_ms.size());
    target.latencies_ms.insert(
        target.latencies_ms.end(),
        source.latencies_ms.begin(),
        source.latencies_ms.end());
  }
}

bool analysis_results_equal_except_runtime(const AnalysisResult& lhs, const AnalysisResult& rhs) {
  return lhs.total_lines_seen == rhs.total_lines_seen && lhs.valid_lines == rhs.valid_lines &&
         lhs.invalid_lines == rhs.invalid_lines && lhs.error_count == rhs.error_count &&
         lhs.top_endpoints == rhs.top_endpoints && lhs.top_ips == rhs.top_ips &&
         lhs.status_counts == rhs.status_counts &&
         lhs.average_latency_ms == rhs.average_latency_ms &&
         lhs.p50_latency_ms == rhs.p50_latency_ms && lhs.p95_latency_ms == rhs.p95_latency_ms &&
         lhs.p99_latency_ms == rhs.p99_latency_ms;
}

LocalStats analyze_single_thread_local(std::string_view input) {
  LocalStats stats;
  reserve_stats_for_input(stats, input.size());
  std::size_t line_begin = 0;

  while (line_begin < input.size()) {
    const std::size_t newline = input.find('\n', line_begin);
    const std::size_t line_end =
        newline == std::string_view::npos ? input.size() : newline;
    analyze_line(input.substr(line_begin, line_end - line_begin), stats);

    if (newline == std::string_view::npos) {
      break;
    }
    line_begin = newline + 1;
  }

  return stats;
}

AnalysisResult finalize_result(
    LocalStats stats,
    double elapsed_ms,
    std::size_t thread_count,
    std::size_t input_bytes) {
  AnalysisResult result;
  std::sort(stats.latencies_ms.begin(), stats.latencies_ms.end());
  result.total_lines_seen = stats.total_lines_seen;
  result.valid_lines = stats.valid_lines;
  result.invalid_lines = stats.invalid_lines;
  result.error_count = stats.error_count;
  result.top_endpoints = top_k(stats.endpoint_counts, kDefaultTopK);
  result.top_ips = top_k(stats.ip_counts, kDefaultTopK);
  result.status_counts = sorted_status_counts(stats.status_counts);
  result.average_latency_ms = average_latency(stats.latencies_ms);
  result.p50_latency_ms = percentile_nearest_rank_from_sorted(stats.latencies_ms, 50);
  result.p95_latency_ms = percentile_nearest_rank_from_sorted(stats.latencies_ms, 95);
  result.p99_latency_ms = percentile_nearest_rank_from_sorted(stats.latencies_ms, 99);
  result.elapsed_ms = elapsed_ms;
  result.throughput_mb_per_sec = throughput(input_bytes, elapsed_ms);
  result.thread_count = thread_count;
  return result;
}

AnalysisResult analyze_single_thread(std::string_view input) {
  const auto start = std::chrono::steady_clock::now();
  LocalStats stats = analyze_single_thread_local(input);
  const auto stop = std::chrono::steady_clock::now();
  const double elapsed_ms =
      std::chrono::duration<double, std::milli>(stop - start).count();
  return finalize_result(std::move(stats), elapsed_ms, 1, input.size());
}

AnalysisResult Analyzer::analyze_lines(const std::vector<std::string>& lines) const {
  LocalStats stats;
  reserve_stats_for_line_count(stats, lines.size());
  std::size_t input_bytes = 0;
  for (const std::string& line : lines) {
    input_bytes += line.size();
    analyze_line(line, stats);
  }
  return finalize_result(std::move(stats), 0.0, 1, input_bytes);
}

AnalysisResult Analyzer::analyze_text(std::string_view text) const {
  return analyze_single_thread(text);
}

}  // namespace pll
