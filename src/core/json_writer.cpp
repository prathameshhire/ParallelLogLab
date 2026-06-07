#include "core/json_writer.hpp"

#include <iomanip>
#include <sstream>
#include <string_view>

namespace pll {
namespace {

std::string escape_json_string(std::string_view value) {
  std::ostringstream escaped;
  for (unsigned char ch : value) {
    switch (ch) {
      case '"':
        escaped << "\\\"";
        break;
      case '\\':
        escaped << "\\\\";
        break;
      case '\b':
        escaped << "\\b";
        break;
      case '\f':
        escaped << "\\f";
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

void write_string_count_pairs(
    std::ostringstream& output,
    const std::vector<std::pair<std::string, std::uint64_t>>& items,
    std::string_view key_name) {
  output << "[";
  for (std::size_t index = 0; index < items.size(); ++index) {
    if (index > 0) {
      output << ", ";
    }
    output << "{\"" << key_name << "\": \"" << escape_json_string(items[index].first)
           << "\", \"count\": " << items[index].second << "}";
  }
  output << "]";
}

void write_status_counts(
    std::ostringstream& output,
    const std::vector<std::pair<int, std::uint64_t>>& items) {
  output << "[";
  for (std::size_t index = 0; index < items.size(); ++index) {
    if (index > 0) {
      output << ", ";
    }
    output << "{\"status\": " << items[index].first << ", \"count\": " << items[index].second
           << "}";
  }
  output << "]";
}

}  // namespace

std::string to_json(const AnalysisResult& result) {
  std::ostringstream output;
  output << std::fixed << std::setprecision(3);
  output << "{\n";
  output << "  \"total_lines_seen\": " << result.total_lines_seen << ",\n";
  output << "  \"valid_lines\": " << result.valid_lines << ",\n";
  output << "  \"invalid_lines\": " << result.invalid_lines << ",\n";
  output << "  \"error_count\": " << result.error_count << ",\n";
  output << "  \"top_endpoints\": ";
  write_string_count_pairs(output, result.top_endpoints, "endpoint");
  output << ",\n";
  output << "  \"top_ips\": ";
  write_string_count_pairs(output, result.top_ips, "ip");
  output << ",\n";
  output << "  \"status_counts\": ";
  write_status_counts(output, result.status_counts);
  output << ",\n";
  output << "  \"average_latency_ms\": " << result.average_latency_ms << ",\n";
  output << "  \"p50_latency_ms\": " << result.p50_latency_ms << ",\n";
  output << "  \"p95_latency_ms\": " << result.p95_latency_ms << ",\n";
  output << "  \"p99_latency_ms\": " << result.p99_latency_ms << ",\n";
  output << "  \"elapsed_ms\": " << result.elapsed_ms << ",\n";
  output << "  \"throughput_mb_per_sec\": " << result.throughput_mb_per_sec << ",\n";
  output << "  \"thread_count\": " << result.thread_count << "\n";
  output << "}";
  return output.str();
}

}  // namespace pll
