#include "threading/parallel_analyzer.hpp"

#include "core/analyzer.hpp"
#include "threading/thread_pool.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace pll {
namespace {

std::size_t normalized_thread_count(std::size_t thread_count) {
  return std::max<std::size_t>(1, thread_count);
}

std::size_t next_line_start(std::string_view input, std::size_t offset) {
  if (offset == 0 || offset >= input.size()) {
    return offset;
  }
  if (input[offset - 1] == '\n') {
    return offset;
  }

  const std::size_t newline = input.find('\n', offset);
  if (newline == std::string_view::npos) {
    return input.size();
  }
  return newline + 1;
}

std::string join_lines_for_compatibility(const std::vector<std::string>& lines) {
  std::size_t total_bytes = 0;
  for (const std::string& line : lines) {
    total_bytes += line.size() + 1;
  }

  std::string joined;
  joined.reserve(total_bytes);
  for (const std::string& line : lines) {
    joined.append(line);
    joined.push_back('\n');
  }
  return joined;
}

}  // namespace

std::vector<std::pair<std::size_t, std::size_t>> compute_line_aligned_chunks(
    std::string_view input,
    std::size_t thread_count) {
  std::vector<std::pair<std::size_t, std::size_t>> chunks;
  if (input.empty()) {
    return chunks;
  }

  const std::size_t desired_chunks = normalized_thread_count(thread_count);
  chunks.reserve(std::min(desired_chunks, input.size()));
  std::size_t begin = 0;

  for (std::size_t index = 1; index < desired_chunks && begin < input.size(); ++index) {
    const std::size_t target = (input.size() * index) / desired_chunks;
    if (target <= begin) {
      continue;
    }

    const std::size_t end = next_line_start(input, target);
    if (end == input.size()) {
      break;
    }
    if (end > begin) {
      chunks.emplace_back(begin, end);
      begin = end;
    }
  }

  if (begin < input.size()) {
    chunks.emplace_back(begin, input.size());
  }

  return chunks;
}

AnalysisResult analyze_parallel(std::string_view input, std::size_t thread_count) {
  const auto start = std::chrono::steady_clock::now();
  const std::vector<std::pair<std::size_t, std::size_t>> chunks =
      compute_line_aligned_chunks(input, thread_count);

  if (chunks.empty()) {
    const auto stop = std::chrono::steady_clock::now();
    const double elapsed_ms =
        std::chrono::duration<double, std::milli>(stop - start).count();
    return finalize_result(LocalStats{}, elapsed_ms, 0, input.size());
  }

  ThreadPool pool(chunks.size());
  std::vector<std::future<LocalStats>> futures;
  futures.reserve(chunks.size());

  for (const auto& chunk : chunks) {
    futures.push_back(pool.submit([input, chunk]() {
      return analyze_single_thread_local(
          input.substr(chunk.first, chunk.second - chunk.first));
    }));
  }

  LocalStats merged;
  for (std::future<LocalStats>& future : futures) {
    merge_local_stats(merged, future.get());
  }

  const auto stop = std::chrono::steady_clock::now();
  const double elapsed_ms =
      std::chrono::duration<double, std::milli>(stop - start).count();
  return finalize_result(std::move(merged), elapsed_ms, chunks.size(), input.size());
}

ParallelAnalyzer::ParallelAnalyzer(std::size_t thread_count)
    : thread_count_(normalized_thread_count(thread_count)) {}

AnalysisResult ParallelAnalyzer::analyze_lines(const std::vector<std::string>& lines) const {
  return analyze_parallel(join_lines_for_compatibility(lines), thread_count_);
}

AnalysisResult ParallelAnalyzer::analyze_text(std::string_view text) const {
  return analyze_parallel(text, thread_count_);
}

std::size_t ParallelAnalyzer::thread_count() const noexcept {
  return thread_count_;
}

}  // namespace pll
