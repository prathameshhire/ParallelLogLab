#include "core/analyzer.hpp"
#include "core/json_writer.hpp"
#include "threading/parallel_analyzer.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using pll::AnalysisResult;

struct FileData {
  std::string path;
  std::string contents;
};

struct AnalyzeOptions {
  std::string path;
  std::size_t thread_count{0};
  bool json{false};
  bool single{false};
  bool compare{false};
};

struct BenchOptions {
  std::string path;
  std::vector<std::size_t> thread_counts;
  std::size_t max_threads{0};
  std::size_t runs{3};
  bool json{false};
};

struct RunTiming {
  double end_to_end_ms{0.0};
  double parse_ms{0.0};
  double parse_throughput_mb_per_sec{0.0};
};

struct BenchSummary {
  std::size_t thread_count{1};
  double best_end_to_end_ms{0.0};
  double average_end_to_end_ms{0.0};
  double worst_end_to_end_ms{0.0};
  double best_parse_ms{0.0};
  double average_parse_ms{0.0};
  double worst_parse_ms{0.0};
  double best_parse_throughput_mb_per_sec{0.0};
  double speedup_vs_one_thread{1.0};
};

void print_usage(std::ostream& output) {
  output << "Usage:\n";
  output << "  pll --help\n";
  output << "  pll analyze <file.log> [--threads <n>] [--json] [--single] [--compare]\n";
  output << "  pll bench <file.log> [--max-threads <n> | --threads <list>] [--runs <n>] [--json]\n";
  output << "\n";
  output << "Examples:\n";
  output << "  pll analyze sample-data/sample_100k.log --threads 4\n";
  output << "  pll analyze sample-data/sample_100k.log --threads 4 --json\n";
  output << "  pll analyze sample-data/sample_100k.log --single\n";
  output << "  pll analyze sample-data/sample_100k.log --compare\n";
  output << "  pll bench sample-data/sample_100k.log --max-threads 8 --runs 5\n";
  output << "  pll bench sample-data/sample_100k.log --threads 1,2,4,8 --runs 3 --json\n";
}

std::size_t default_thread_count() {
  const unsigned int detected = std::thread::hardware_concurrency();
  return detected == 0 ? 1 : static_cast<std::size_t>(detected);
}

std::size_t parse_positive_size(const std::string& value, const std::string& option_name) {
  if (value.empty() || value.front() == '-') {
    throw std::runtime_error(option_name + " must be a positive integer");
  }

  std::size_t parsed_chars = 0;
  unsigned long long parsed = 0;
  try {
    parsed = std::stoull(value, &parsed_chars, 10);
  } catch (const std::exception&) {
    throw std::runtime_error(option_name + " must be a positive integer");
  }

  if (parsed_chars != value.size() || parsed == 0) {
    throw std::runtime_error(option_name + " must be a positive integer");
  }
  return static_cast<std::size_t>(parsed);
}

std::string read_option_value(int& index, int argc, char** argv, const std::string& option_name) {
  if (index + 1 >= argc) {
    throw std::runtime_error("missing value for " + option_name);
  }
  ++index;
  return argv[index];
}

std::vector<std::size_t> parse_thread_list(const std::string& value) {
  if (value.empty()) {
    throw std::runtime_error("--threads must not be empty");
  }

  std::vector<std::size_t> threads;
  std::size_t begin = 0;
  while (begin <= value.size()) {
    const std::size_t comma = value.find(',', begin);
    const std::size_t end = comma == std::string::npos ? value.size() : comma;
    const std::string token = value.substr(begin, end - begin);
    threads.push_back(parse_positive_size(token, "--threads"));

    if (comma == std::string::npos) {
      break;
    }
    begin = comma + 1;
  }

  std::sort(threads.begin(), threads.end());
  threads.erase(std::unique(threads.begin(), threads.end()), threads.end());
  return threads;
}

std::vector<std::size_t> thread_counts_from_max(std::size_t max_threads) {
  std::vector<std::size_t> counts;
  for (std::size_t count = 1; count <= max_threads; count *= 2) {
    counts.push_back(count);
    if (count > max_threads / 2) {
      break;
    }
  }
  if (counts.empty() || counts.back() != max_threads) {
    counts.push_back(max_threads);
  }
  return counts;
}

void ensure_one_thread_baseline(std::vector<std::size_t>& thread_counts) {
  thread_counts.push_back(1);
  std::sort(thread_counts.begin(), thread_counts.end());
  thread_counts.erase(std::unique(thread_counts.begin(), thread_counts.end()), thread_counts.end());
}

FileData read_file(const std::string& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw std::runtime_error("failed to open input file: " + path);
  }

  std::ostringstream buffer;
  buffer << input.rdbuf();
  if (!input.eof() && input.bad()) {
    throw std::runtime_error("failed while reading input file: " + path);
  }

  return FileData{path, buffer.str()};
}

double mib_per_second(std::size_t bytes, double elapsed_ms) {
  if (bytes == 0 || elapsed_ms <= 0.0) {
    return 0.0;
  }
  const double mib = static_cast<double>(bytes) / (1024.0 * 1024.0);
  return mib / (elapsed_ms / 1000.0);
}

std::string format_bytes(std::size_t bytes) {
  std::ostringstream output;
  output << bytes << " bytes";
  if (bytes > 0) {
    output << " (" << std::fixed << std::setprecision(3)
           << (static_cast<double>(bytes) / (1024.0 * 1024.0)) << " MiB)";
  }
  return output.str();
}

void print_pairs(
    std::ostream& output,
    const std::vector<std::pair<std::string, std::uint64_t>>& pairs,
    const std::string& empty_message) {
  if (pairs.empty()) {
    output << "  " << empty_message << "\n";
    return;
  }

  for (const auto& item : pairs) {
    output << "  " << item.first << ": " << item.second << "\n";
  }
}

void print_status_counts(std::ostream& output, const AnalysisResult& result) {
  if (result.status_counts.empty()) {
    output << "  none\n";
    return;
  }
  for (const auto& item : result.status_counts) {
    output << "  " << item.first << ": " << item.second << "\n";
  }
}

void print_analysis_summary(
    std::ostream& output,
    const FileData& file,
    const AnalysisResult& result,
    const std::string& mode_label) {
  output << "ParallelLogLab analysis\n";
  output << "Mode: " << mode_label << "\n";
  output << "File: " << file.path << "\n";
  output << "File size: " << format_bytes(file.contents.size()) << "\n";
  output << "Total lines seen: " << result.total_lines_seen << "\n";
  output << "Valid lines: " << result.valid_lines << "\n";
  output << "Invalid lines: " << result.invalid_lines << "\n";
  output << "Errors: " << result.error_count << "\n";
  output << "Elapsed time: " << std::fixed << std::setprecision(3) << result.elapsed_ms << " ms\n";
  output << "Throughput: " << std::fixed << std::setprecision(3)
         << result.throughput_mb_per_sec << " MiB/s\n";
  output << "Thread count: " << result.thread_count << "\n";
  output << "Avg latency: " << std::fixed << std::setprecision(3)
         << result.average_latency_ms << " ms\n";
  output << "p50/p95/p99 latency: " << result.p50_latency_ms << " / " << result.p95_latency_ms
         << " / " << result.p99_latency_ms << " ms\n";
  output << "Status counts:\n";
  print_status_counts(output, result);
  output << "Top endpoints:\n";
  print_pairs(output, result.top_endpoints, "none");
  output << "Top IPs:\n";
  print_pairs(output, result.top_ips, "none");
}

AnalyzeOptions parse_analyze_options(int argc, char** argv) {
  if (argc < 3) {
    throw std::runtime_error("analyze requires a file path");
  }

  AnalyzeOptions options;
  options.path = argv[2];
  for (int index = 3; index < argc; ++index) {
    const std::string arg = argv[index];
    if (arg == "--threads") {
      options.thread_count = parse_positive_size(read_option_value(index, argc, argv, arg), arg);
      continue;
    }
    if (arg == "--json") {
      options.json = true;
      continue;
    }
    if (arg == "--single") {
      options.single = true;
      continue;
    }
    if (arg == "--compare") {
      options.compare = true;
      continue;
    }
    throw std::runtime_error("unknown analyze argument: " + arg);
  }

  if (options.single && options.compare) {
    throw std::runtime_error("--single and --compare cannot be used together");
  }
  if (options.single && options.thread_count != 0) {
    throw std::runtime_error("--single cannot be combined with --threads");
  }
  if (options.compare && options.json) {
    throw std::runtime_error("--compare does not support --json yet");
  }
  return options;
}

BenchOptions parse_bench_options(int argc, char** argv) {
  if (argc < 3) {
    throw std::runtime_error("bench requires a file path");
  }

  BenchOptions options;
  options.path = argv[2];
  for (int index = 3; index < argc; ++index) {
    const std::string arg = argv[index];
    if (arg == "--max-threads") {
      options.max_threads = parse_positive_size(read_option_value(index, argc, argv, arg), arg);
      continue;
    }
    if (arg == "--threads") {
      options.thread_counts = parse_thread_list(read_option_value(index, argc, argv, arg));
      continue;
    }
    if (arg == "--runs") {
      options.runs = parse_positive_size(read_option_value(index, argc, argv, arg), arg);
      continue;
    }
    if (arg == "--json") {
      options.json = true;
      continue;
    }
    throw std::runtime_error("unknown bench argument: " + arg);
  }

  if (!options.thread_counts.empty() && options.max_threads != 0) {
    throw std::runtime_error("use either --threads or --max-threads, not both");
  }
  if (options.thread_counts.empty()) {
    const std::size_t max_threads = options.max_threads == 0 ? default_thread_count() : options.max_threads;
    options.thread_counts = thread_counts_from_max(max_threads);
  }
  ensure_one_thread_baseline(options.thread_counts);
  return options;
}

AnalysisResult analyze_with_mode(std::string_view input, bool single, std::size_t thread_count) {
  if (single) {
    return pll::analyze_single_thread(input);
  }
  return pll::analyze_parallel(input, thread_count == 0 ? default_thread_count() : thread_count);
}

int run_analyze(const AnalyzeOptions& options) {
  const FileData file = read_file(options.path);

  if (options.compare) {
    const std::size_t requested_threads =
        options.thread_count == 0 ? default_thread_count() : options.thread_count;
    const pll::AnalysisResult single = pll::analyze_single_thread(file.contents);
    const pll::AnalysisResult parallel = pll::analyze_parallel(file.contents, requested_threads);
    const double speedup =
        parallel.elapsed_ms > 0.0 ? single.elapsed_ms / parallel.elapsed_ms : 0.0;

    print_analysis_summary(std::cout, file, parallel, "parallel");
    std::cout << "\nCompare mode:\n";
    std::cout << "  Single-thread elapsed: " << std::fixed << std::setprecision(3)
              << single.elapsed_ms << " ms\n";
    std::cout << "  Parallel elapsed: " << std::fixed << std::setprecision(3)
              << parallel.elapsed_ms << " ms\n";
    std::cout << "  Parallel threads: " << parallel.thread_count << "\n";
    std::cout << "  Speedup: " << std::fixed << std::setprecision(3) << speedup << "x\n";
    return 0;
  }

  const pll::AnalysisResult result =
      analyze_with_mode(file.contents, options.single, options.thread_count);
  if (options.json) {
    std::cout << pll::to_json(result) << "\n";
    return 0;
  }

  const std::string mode =
      options.single ? "single-thread" : "parallel";
  print_analysis_summary(std::cout, file, result, mode);
  return 0;
}

RunTiming run_bench_once(const std::string& path, std::size_t thread_count) {
  const auto end_to_end_start = std::chrono::steady_clock::now();
  const FileData file = read_file(path);
  const pll::AnalysisResult result =
      thread_count == 1 ? pll::analyze_single_thread(file.contents)
                        : pll::analyze_parallel(file.contents, thread_count);
  const auto end_to_end_stop = std::chrono::steady_clock::now();

  RunTiming timing;
  timing.end_to_end_ms =
      std::chrono::duration<double, std::milli>(end_to_end_stop - end_to_end_start).count();
  timing.parse_ms = result.elapsed_ms;
  timing.parse_throughput_mb_per_sec = result.throughput_mb_per_sec;
  return timing;
}

double average_of(const std::vector<double>& values) {
  if (values.empty()) {
    return 0.0;
  }
  const double sum = std::accumulate(values.begin(), values.end(), 0.0);
  return sum / static_cast<double>(values.size());
}

BenchSummary summarize_timings(std::size_t thread_count, const std::vector<RunTiming>& timings) {
  std::vector<double> end_to_end;
  std::vector<double> parse;
  std::vector<double> throughput;
  end_to_end.reserve(timings.size());
  parse.reserve(timings.size());
  throughput.reserve(timings.size());

  for (const RunTiming& timing : timings) {
    end_to_end.push_back(timing.end_to_end_ms);
    parse.push_back(timing.parse_ms);
    throughput.push_back(timing.parse_throughput_mb_per_sec);
  }

  BenchSummary summary;
  summary.thread_count = thread_count;
  summary.best_end_to_end_ms = *std::min_element(end_to_end.begin(), end_to_end.end());
  summary.average_end_to_end_ms = average_of(end_to_end);
  summary.worst_end_to_end_ms = *std::max_element(end_to_end.begin(), end_to_end.end());
  summary.best_parse_ms = *std::min_element(parse.begin(), parse.end());
  summary.average_parse_ms = average_of(parse);
  summary.worst_parse_ms = *std::max_element(parse.begin(), parse.end());
  summary.best_parse_throughput_mb_per_sec =
      *std::max_element(throughput.begin(), throughput.end());
  return summary;
}

std::vector<BenchSummary> run_benchmarks(const BenchOptions& options) {
  std::vector<BenchSummary> summaries;
  summaries.reserve(options.thread_counts.size());

  for (std::size_t thread_count : options.thread_counts) {
    std::vector<RunTiming> timings;
    timings.reserve(options.runs);
    for (std::size_t run = 0; run < options.runs; ++run) {
      timings.push_back(run_bench_once(options.path, thread_count));
    }
    summaries.push_back(summarize_timings(thread_count, timings));
  }

  const auto baseline_it = std::find_if(summaries.begin(), summaries.end(), [](const auto& summary) {
    return summary.thread_count == 1;
  });
  const double baseline = baseline_it == summaries.end() ? 0.0 : baseline_it->average_parse_ms;
  for (BenchSummary& summary : summaries) {
    summary.speedup_vs_one_thread =
        summary.average_parse_ms > 0.0 && baseline > 0.0 ? baseline / summary.average_parse_ms : 0.0;
  }
  return summaries;
}

void print_benchmark_summary(
    std::ostream& output,
    const BenchOptions& options,
    const std::vector<BenchSummary>& summaries) {
  output << "ParallelLogLab benchmark\n";
  output << "File: " << options.path << "\n";
  output << "Runs per thread count: " << options.runs << "\n";
  output << "Timing note: end-to-end includes file read and analysis; parse-only is timed inside the analyzer.\n";
  output << "\n";
  output << std::setw(8) << "threads" << std::setw(14) << "parse best"
         << std::setw(14) << "parse avg" << std::setw(14) << "parse worst"
         << std::setw(14) << "e2e best" << std::setw(14) << "e2e avg"
         << std::setw(14) << "e2e worst" << std::setw(14) << "MiB/s"
         << std::setw(12) << "speedup" << "\n";

  for (const BenchSummary& summary : summaries) {
    output << std::setw(8) << summary.thread_count << std::fixed << std::setprecision(3)
           << std::setw(14) << summary.best_parse_ms << std::setw(14)
           << summary.average_parse_ms << std::setw(14) << summary.worst_parse_ms
           << std::setw(14) << summary.best_end_to_end_ms << std::setw(14)
           << summary.average_end_to_end_ms << std::setw(14) << summary.worst_end_to_end_ms
           << std::setw(14) << summary.best_parse_throughput_mb_per_sec << std::setw(11)
           << summary.speedup_vs_one_thread << "x\n";
  }
}

std::string escape_json(std::string_view value) {
  std::ostringstream escaped;
  for (unsigned char ch : value) {
    switch (ch) {
      case '"':
        escaped << "\\\"";
        break;
      case '\\':
        escaped << "\\\\";
        break;
      case '\n':
        escaped << "\\n";
        break;
      case '\r':
        escaped << "\\r";
        break;
      case '\t':
        escaped << "\\t";
        break;
      default:
        if (ch < 0x20) {
          escaped << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                  << static_cast<int>(ch) << std::dec << std::setfill(' ');
        } else {
          escaped << static_cast<char>(ch);
        }
        break;
    }
  }
  return escaped.str();
}

void print_benchmark_json(
    std::ostream& output,
    const BenchOptions& options,
    const std::vector<BenchSummary>& summaries) {
  output << std::fixed << std::setprecision(3);
  output << "{\n";
  output << "  \"file\": \"" << escape_json(options.path) << "\",\n";
  output << "  \"runs\": " << options.runs << ",\n";
  output << "  \"timing_note\": \"end_to_end_ms includes file read and analysis; parse_ms is timed inside the analyzer\",\n";
  output << "  \"results\": [\n";
  for (std::size_t index = 0; index < summaries.size(); ++index) {
    const BenchSummary& summary = summaries[index];
    output << "    {\"thread_count\": " << summary.thread_count
           << ", \"best_parse_ms\": " << summary.best_parse_ms
           << ", \"average_parse_ms\": " << summary.average_parse_ms
           << ", \"worst_parse_ms\": " << summary.worst_parse_ms
           << ", \"best_end_to_end_ms\": " << summary.best_end_to_end_ms
           << ", \"average_end_to_end_ms\": " << summary.average_end_to_end_ms
           << ", \"worst_end_to_end_ms\": " << summary.worst_end_to_end_ms
           << ", \"best_parse_throughput_mb_per_sec\": "
           << summary.best_parse_throughput_mb_per_sec
           << ", \"speedup_vs_one_thread\": " << summary.speedup_vs_one_thread << "}";
    if (index + 1 < summaries.size()) {
      output << ",";
    }
    output << "\n";
  }
  output << "  ]\n";
  output << "}\n";
}

int run_bench(const BenchOptions& options) {
  const std::vector<BenchSummary> summaries = run_benchmarks(options);
  if (options.json) {
    print_benchmark_json(std::cout, options, summaries);
  } else {
    print_benchmark_summary(std::cout, options, summaries);
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    if (argc <= 1) {
      print_usage(std::cout);
      return 0;
    }

    const std::string command = argv[1];
    if (command == "--help" || command == "-h") {
      print_usage(std::cout);
      return 0;
    }
    if (command == "analyze") {
      return run_analyze(parse_analyze_options(argc, argv));
    }
    if (command == "bench") {
      return run_bench(parse_bench_options(argc, argv));
    }

    throw std::runtime_error("unknown command: " + command);
  } catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << "\n\n";
    print_usage(std::cerr);
    return 1;
  }
}
