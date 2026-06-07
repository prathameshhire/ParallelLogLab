#pragma once

#include "core/metrics.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pll {

std::vector<std::pair<std::size_t, std::size_t>> compute_line_aligned_chunks(
    std::string_view input,
    std::size_t thread_count);

AnalysisResult analyze_parallel(std::string_view input, std::size_t thread_count);

class ParallelAnalyzer {
 public:
  explicit ParallelAnalyzer(std::size_t thread_count = 1);

  AnalysisResult analyze_lines(const std::vector<std::string>& lines) const;
  AnalysisResult analyze_text(std::string_view text) const;
  std::size_t thread_count() const noexcept;

 private:
  std::size_t thread_count_{1};
};

}  // namespace pll
