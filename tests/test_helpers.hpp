#pragma once

#include "core/metrics.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace pll_test {

inline void require(bool condition, const std::string& message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

inline void require_close(double actual, double expected, const std::string& message) {
  if (std::fabs(actual - expected) > 0.0001) {
    throw std::runtime_error(message);
  }
}

inline void require_analysis_equal_ignoring_runtime(
    const pll::AnalysisResult& expected,
    const pll::AnalysisResult& actual,
    const char* context) {
  const std::string prefix = std::string(context) + ": ";
  require(expected.total_lines_seen == actual.total_lines_seen,
          prefix + "total_lines_seen mismatch");
  require(expected.valid_lines == actual.valid_lines, prefix + "valid_lines mismatch");
  require(expected.invalid_lines == actual.invalid_lines,
          prefix + "invalid_lines mismatch");
  require(expected.error_count == actual.error_count, prefix + "error_count mismatch");
  require(expected.top_endpoints == actual.top_endpoints,
          prefix + "top_endpoints mismatch");
  require(expected.top_ips == actual.top_ips, prefix + "top_ips mismatch");
  require(expected.status_counts == actual.status_counts,
          prefix + "status_counts mismatch");
  require_close(
      expected.average_latency_ms,
      actual.average_latency_ms,
      prefix + "average_latency_ms mismatch");
  require(expected.p50_latency_ms == actual.p50_latency_ms,
          prefix + "p50_latency_ms mismatch");
  require(expected.p95_latency_ms == actual.p95_latency_ms,
          prefix + "p95_latency_ms mismatch");
  require(expected.p99_latency_ms == actual.p99_latency_ms,
          prefix + "p99_latency_ms mismatch");
}

}  // namespace pll_test
