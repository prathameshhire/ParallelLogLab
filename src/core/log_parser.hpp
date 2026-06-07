#pragma once

#include "core/log_entry.hpp"
#include "core/parse_result.hpp"

#include <cstddef>
#include <string_view>

namespace pll {

struct ParsedLogLineView {
  std::string_view timestamp;
  std::string_view ip;
  std::string_view method;
  std::string_view path;
  int status{0};
  int latency_ms{0};
};

// Returned views point into the input line and must not outlive that buffer.
bool parse_line_view(std::string_view line, ParsedLogLineView& out);
bool parse_line(std::string_view line, LogEntry& out);
bool is_empty_log_line(std::string_view line);
LocalParseResult parse_range(std::string_view input, std::size_t begin, std::size_t end);

}  // namespace pll
