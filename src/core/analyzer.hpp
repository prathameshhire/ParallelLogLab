#pragma once

#include "core/metrics.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace pll {

LocalStats analyze_single_thread_local(std::string_view input);
AnalysisResult finalize_result(
    LocalStats stats,
    double elapsed_ms,
    std::size_t thread_count,
    std::size_t input_bytes);
AnalysisResult analyze_single_thread(std::string_view input);

class Analyzer {
 public:
  AnalysisResult analyze_lines(const std::vector<std::string>& lines) const;
  AnalysisResult analyze_text(std::string_view text) const;
};

}  // namespace pll
