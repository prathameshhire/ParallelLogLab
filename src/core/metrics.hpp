#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pll {

struct LocalStats {
  std::uint64_t total_lines_seen{0};
  std::uint64_t valid_lines{0};
  std::uint64_t invalid_lines{0};
  std::uint64_t error_count{0};
  std::unordered_map<std::string, std::uint64_t> endpoint_counts;
  std::unordered_map<std::string, std::uint64_t> ip_counts;
  std::unordered_map<int, std::uint64_t> status_counts;
  std::vector<int> latencies_ms;
};

struct AnalysisResult {
  std::uint64_t total_lines_seen{0};
  std::uint64_t valid_lines{0};
  std::uint64_t invalid_lines{0};
  std::uint64_t error_count{0};
  std::vector<std::pair<std::string, std::uint64_t>> top_endpoints;
  std::vector<std::pair<std::string, std::uint64_t>> top_ips;
  std::vector<std::pair<int, std::uint64_t>> status_counts;
  double average_latency_ms{0.0};
  int p50_latency_ms{0};
  int p95_latency_ms{0};
  int p99_latency_ms{0};
  double elapsed_ms{0.0};
  double throughput_mb_per_sec{0.0};
  std::size_t thread_count{1};
};

std::vector<std::pair<std::string, std::uint64_t>> top_k(
    const std::unordered_map<std::string, std::uint64_t>& counts,
    std::size_t k);

int percentile_nearest_rank(const std::vector<int>& values, int percentile);
void merge_local_stats(LocalStats& target, LocalStats&& source);

bool analysis_results_equal_except_runtime(const AnalysisResult& lhs, const AnalysisResult& rhs);

}  // namespace pll
