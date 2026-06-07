#include "core/analyzer.hpp"
#include "core/json_writer.hpp"
#include "test_helpers.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using pll_test::require;
using pll_test::require_close;

void run_analyzer_tests() {
  const std::string single_line =
      "2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 200 34\n";
  const pll::LocalStats single_stats = pll::analyze_single_thread_local(single_line);
  require(single_stats.total_lines_seen == 1, "single line total mismatch");
  require(single_stats.valid_lines == 1, "single line valid count mismatch");
  require(single_stats.invalid_lines == 0, "single line invalid count mismatch");
  require(single_stats.error_count == 0, "single line error count mismatch");
  require(single_stats.endpoint_counts.at("/api/users") == 1, "single line endpoint count mismatch");
  require(single_stats.ip_counts.at("192.168.1.4") == 1, "single line IP count mismatch");
  require(single_stats.status_counts.at(200) == 1, "single line status count mismatch");
  require(single_stats.latencies_ms.size() == 1 && single_stats.latencies_ms[0] == 34,
          "single line latency mismatch");

  const std::string input =
      "2026-06-06T10:15:20Z 10.0.0.2 GET /api/z 200 10\n"
      "2026-06-06T10:15:21Z 10.0.0.1 GET /api/a 200 20\n"
      "2026-06-06T10:15:22Z 10.0.0.2 POST /api/a 500 30\n"
      "2026-06-06T10:15:23Z 10.0.0.3 GET /api/b 404 40\n"
      "2026-06-06T10:15:24Z 10.0.0.1 DELETE /api/b 503 50\n"
      "malformed line\n";

  const pll::AnalysisResult result = pll::analyze_single_thread(input);
  require(result.total_lines_seen == 6, "total lines mismatch");
  require(result.valid_lines == 5, "valid lines mismatch");
  require(result.invalid_lines == 1, "invalid lines mismatch");
  require(result.error_count == 2, "status >= 500 error count mismatch");

  require(result.top_endpoints.size() == 3, "endpoint top-k size mismatch");
  require(result.top_endpoints[0] == std::make_pair(std::string("/api/a"), std::uint64_t{2}),
          "top endpoint first entry mismatch");
  require(result.top_endpoints[1] == std::make_pair(std::string("/api/b"), std::uint64_t{2}),
          "top endpoint tie ordering mismatch");
  require(result.top_endpoints[2] == std::make_pair(std::string("/api/z"), std::uint64_t{1}),
          "top endpoint third entry mismatch");

  require(result.top_ips.size() == 3, "IP top-k size mismatch");
  require(result.top_ips[0] == std::make_pair(std::string("10.0.0.1"), std::uint64_t{2}),
          "top IP tie ordering mismatch");
  require(result.top_ips[1] == std::make_pair(std::string("10.0.0.2"), std::uint64_t{2}),
          "top IP second entry mismatch");

  require(result.status_counts.size() == 4, "status distribution size mismatch");
  require(result.status_counts[0] == std::make_pair(200, std::uint64_t{2}),
          "status 200 count mismatch");
  require(result.status_counts[1] == std::make_pair(404, std::uint64_t{1}),
          "status sort order mismatch");
  require(result.status_counts[2] == std::make_pair(500, std::uint64_t{1}),
          "status 500 count mismatch");
  require(result.status_counts[3] == std::make_pair(503, std::uint64_t{1}),
          "status 503 count mismatch");

  require_close(result.average_latency_ms, 30.0, "average latency mismatch");
  require(result.p50_latency_ms == 30, "p50 latency mismatch");
  require(result.p95_latency_ms == 50, "p95 latency mismatch");
  require(result.p99_latency_ms == 50, "p99 latency mismatch");
  require(result.thread_count == 1, "single-thread result should report one thread");

  const pll::AnalysisResult empty = pll::analyze_single_thread("");
  require(empty.total_lines_seen == 0, "empty input total lines mismatch");
  require(empty.valid_lines == 0, "empty input valid lines mismatch");
  require(empty.invalid_lines == 0, "empty input invalid lines mismatch");
  require(empty.average_latency_ms == 0.0, "empty input average latency mismatch");
  require(empty.p50_latency_ms == 0, "empty input p50 mismatch");
  require(empty.p95_latency_ms == 0, "empty input p95 mismatch");
  require(empty.p99_latency_ms == 0, "empty input p99 mismatch");

  const std::unordered_map<std::string, std::uint64_t> tie_counts = {
      {"/api/b", 2},
      {"/api/a", 2},
      {"/api/c", 1},
  };
  const auto top_two = pll::top_k(tie_counts, 2);
  require(top_two.size() == 2, "top_k should return requested item count");
  require(top_two[0] == std::make_pair(std::string("/api/a"), std::uint64_t{2}),
          "top_k should sort equal counts alphabetically");
  require(top_two[1] == std::make_pair(std::string("/api/b"), std::uint64_t{2}),
          "top_k tie ordering second item mismatch");

  const std::vector<int> empty_latencies;
  const std::vector<int> one_latency = {77};
  const std::vector<int> even_latencies = {40, 10, 30, 20};
  const std::vector<int> odd_latencies = {50, 10, 40, 20, 30};
  require(pll::percentile_nearest_rank(empty_latencies, 50) == 0,
          "empty percentile should be zero");
  require(pll::percentile_nearest_rank(one_latency, 99) == 77,
          "single-element percentile should return only value");
  require(pll::percentile_nearest_rank(even_latencies, 50) == 20,
          "even p50 nearest-rank mismatch");
  require(pll::percentile_nearest_rank(even_latencies, 95) == 40,
          "even p95 nearest-rank mismatch");
  require(pll::percentile_nearest_rank(odd_latencies, 50) == 30,
          "odd p50 nearest-rank mismatch");
  require(pll::percentile_nearest_rank(odd_latencies, 99) == 50,
          "odd p99 nearest-rank mismatch");

  const std::string json = pll::to_json(result);
  require(json.front() == '{' && json.back() == '}', "json should look like an object");
  require(json.find("\"total_lines_seen\"") != std::string::npos,
          "json output missing total_lines_seen");
  require(json.find("\"top_endpoints\"") != std::string::npos, "json output missing top_endpoints");
  require(json.find("\"status_counts\"") != std::string::npos, "json output missing status_counts");
  require(json.find("\"average_latency_ms\"") != std::string::npos,
          "json output missing average_latency_ms");
  require(json.find("\"thread_count\"") != std::string::npos, "json output missing thread_count");

  std::string escaped_endpoint = "/api/quote\"slash\\newline\ncontrol";
  escaped_endpoint.push_back('\x01');
  pll::AnalysisResult escaping;
  escaping.top_endpoints.push_back({escaped_endpoint, 1});
  escaping.top_ips.push_back({"10.0.0.1\t", 1});
  const std::string escaped_json = pll::to_json(escaping);
  require(escaped_json.find("/api/quote\\\"slash\\\\newline\\ncontrol\\u0001") !=
              std::string::npos,
          "json output did not escape endpoint string");
  require(escaped_json.find("10.0.0.1\\t") != std::string::npos,
          "json output did not escape tab control character");
}
