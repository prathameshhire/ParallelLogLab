#include "core/analyzer.hpp"
#include "threading/parallel_analyzer.hpp"
#include "test_helpers.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using pll_test::require;
using pll_test::require_analysis_equal_ignoring_runtime;

namespace {

std::string valid_line(
    const std::string& path,
    int status,
    int latency,
    const std::string& ip = "192.168.1.1") {
  return "2026-06-06T10:15:22Z " + ip + " GET " + path + " " + std::to_string(status) +
         " " + std::to_string(latency);
}

std::string small_fixture() {
  return
      "2026-06-06T10:15:20Z 10.0.0.1 GET /api/users 200 10\n"
      "2026-06-06T10:15:21Z 10.0.0.2 POST /api/users 201 20\n"
      "2026-06-06T10:15:22Z 10.0.0.1 GET /api/orders 500 30\n"
      "malformed\n"
      "2026-06-06T10:15:23Z 10.0.0.3 GET /health 204 5\n";
}

std::string generated_logs(std::size_t count, bool trailing_newline) {
  const std::vector<std::string> methods = {"GET", "POST", "PUT", "DELETE"};
  const std::vector<std::string> paths = {"/api/users", "/api/orders", "/health", "/api/search"};
  const std::vector<int> statuses = {200, 201, 204, 400, 404, 500, 503};

  std::string logs;
  for (std::size_t index = 0; index < count; ++index) {
    logs += "2026-06-06T10:15:22Z 192.168.1.";
    logs += std::to_string((index % 250) + 1);
    logs += " ";
    logs += methods[index % methods.size()];
    logs += " ";
    logs += paths[index % paths.size()];
    logs += " ";
    logs += std::to_string(statuses[index % statuses.size()]);
    logs += " ";
    logs += std::to_string(static_cast<int>(index % 100));
    if (trailing_newline || index + 1 < count) {
      logs.push_back('\n');
    }
  }
  return logs;
}

void require_chunks_cover_bytes_once(std::string_view input, std::size_t thread_count) {
  const auto chunks = pll::compute_line_aligned_chunks(input, thread_count);
  if (input.empty()) {
    require(chunks.empty(), "empty input should not produce chunks");
    return;
  }

  require(!chunks.empty(), "non-empty input should produce chunks");
  require(chunks.front().first == 0, "first chunk should start at byte zero");
  require(chunks.back().second == input.size(), "last chunk should end at input size");

  std::size_t expected_begin = 0;
  std::uint64_t covered_bytes = 0;
  for (const auto& chunk : chunks) {
    require(chunk.first == expected_begin, "chunks should be contiguous");
    require(chunk.first < chunk.second, "chunks should not be empty");
    require(chunk.second <= input.size(), "chunk end exceeds input size");
    require(chunk.first == 0 || input[chunk.first - 1] == '\n',
            "chunk starts in the middle of a line");
    require(chunk.second == input.size() || input[chunk.second - 1] == '\n',
            "chunk ends in the middle of a line");

    covered_bytes += static_cast<std::uint64_t>(chunk.second - chunk.first);
    expected_begin = chunk.second;
  }

  require(covered_bytes == input.size(), "chunks should cover every byte exactly once");
}

void require_parallel_matches_single(std::string_view input, std::size_t thread_count) {
  const pll::AnalysisResult single = pll::analyze_single_thread(input);
  const pll::AnalysisResult parallel = pll::analyze_parallel(input, thread_count);
  require_analysis_equal_ignoring_runtime(single, parallel, "parallel equivalence");
  require(parallel.thread_count == pll::compute_line_aligned_chunks(input, thread_count).size(),
          "parallel result thread_count should equal actual chunk count");
}

void require_first_chunk_end(
    std::string_view input,
    std::size_t thread_count,
    std::size_t expected_end,
    const char* message) {
  const auto chunks = pll::compute_line_aligned_chunks(input, thread_count);
  require(!chunks.empty(), "expected at least one chunk");
  require(chunks.front().second == expected_end, message);
}

}  // namespace

void run_parallel_tests() {
  const std::string exact_newline_target = "aaaaa\nbbbb";
  require_chunks_cover_bytes_once(exact_newline_target, 2);
  require_first_chunk_end(exact_newline_target, 2, 6, "target exactly on newline mismatch");

  const std::string one_byte_before_newline = "aaaaaa\nbbb";
  require_chunks_cover_bytes_once(one_byte_before_newline, 2);
  require_first_chunk_end(
      one_byte_before_newline,
      2,
      7,
      "target one byte before newline mismatch");

  const std::string one_byte_after_newline = "aaaa\nbbbbb";
  require_chunks_cover_bytes_once(one_byte_after_newline, 2);
  require_first_chunk_end(
      one_byte_after_newline,
      2,
      5,
      "target one byte after newline mismatch");

  const std::string long_path_line =
      valid_line("/api/" + std::string(240, 'x'), 200, 15, "10.0.0.1");
  const std::string long_path_chunk_input = long_path_line + "\n" + valid_line("/api/next", 201, 9);
  require_chunks_cover_bytes_once(long_path_chunk_input, 4);
  require_first_chunk_end(
      long_path_chunk_input,
      4,
      long_path_line.size() + 1,
      "target inside long path should advance to line boundary");

  const std::string chunk_fixture =
      "one long synthetic line for chunking\n"
      "two\n"
      "three is longer than two\n"
      "\n"
      "five without trailing newline";
  require_chunks_cover_bytes_once(chunk_fixture, 1);
  require_chunks_cover_bytes_once(chunk_fixture, 0);
  require_chunks_cover_bytes_once(chunk_fixture, 2);
  require_chunks_cover_bytes_once(chunk_fixture, 4);
  require_chunks_cover_bytes_once(chunk_fixture, 32);

  const std::string small = small_fixture();
  require_parallel_matches_single(small, 0);
  require_parallel_matches_single(small, 1);
  require_parallel_matches_single(small, 2);
  require_parallel_matches_single(small, 4);
  require_parallel_matches_single(small, 8);
  require_parallel_matches_single(small, 32);

  const std::string generated = generated_logs(257, true);
  require_parallel_matches_single(generated, 1);
  require_parallel_matches_single(generated, 2);
  require_parallel_matches_single(generated, 4);
  require_parallel_matches_single(generated, 8);
  require_parallel_matches_single(generated, 1024);

  const std::string very_long_line = valid_line("/api/" + std::string(4096, 'z'), 200, 123);
  require_parallel_matches_single(very_long_line, 8);

  std::string many_short_lines;
  for (int index = 0; index < 1000; ++index) {
    many_short_lines += valid_line("/h", 200, index % 100);
    many_short_lines.push_back('\n');
  }
  require_parallel_matches_single(many_short_lines, 8);

  const std::string malformed_only =
      "bad\n"
      "2026-06-06T10:15:22Z missing fields\n"
      "2026-06-06T10:15:22Z 192.168.1.1 GET /api/users nope 5";
  require_parallel_matches_single(malformed_only, 8);
  require(pll::analyze_parallel(malformed_only, 8).invalid_lines == 3,
          "malformed-only input should count all non-empty lines invalid");

  const std::string mixed_crlf_lf =
      valid_line("/api/users", 200, 10) + "\r\n" +
      valid_line("/api/orders", 500, 20, "192.168.1.2") + "\n" +
      "bad\r\n" +
      valid_line("/api/cart", 204, 1);
  require_parallel_matches_single(mixed_crlf_lf, 8);

  const std::string no_trailing_newline = generated_logs(64, false);
  require_parallel_matches_single(no_trailing_newline, 4);

  const pll::AnalysisResult empty_single = pll::analyze_single_thread("");
  const pll::AnalysisResult empty_parallel = pll::analyze_parallel("", 4);
  require(pll::analysis_results_equal_except_runtime(empty_single, empty_parallel),
          "empty parallel result differs from single-thread result");
  require(empty_parallel.thread_count == 0, "empty input should use zero worker chunks");

  const std::string malformed =
      "bad\n"
      "2026-06-06T10:15:20Z 10.0.0.1 GET /api/users 200 10\n"
      "2026-06-06T10:15:21Z 10.0.0.2 POST /api/users nope 20\n"
      "2026-06-06T10:15:22Z 10.0.0.1 GET /api/orders 500 30";
  require_parallel_matches_single(malformed, 8);
}
