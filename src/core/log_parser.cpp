#include "core/log_parser.hpp"

#include <charconv>
#include <cctype>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace pll {
namespace {

bool is_space(char value) {
  return std::isspace(static_cast<unsigned char>(value)) != 0;
}

std::string_view trim_line(std::string_view line) {
  while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
    line.remove_prefix(1);
  }

  if (!line.empty() && line.back() == '\r') {
    line.remove_suffix(1);
  }

  while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) {
    line.remove_suffix(1);
  }

  return line;
}

bool next_token(std::string_view& line, std::string_view& token) {
  while (!line.empty() && is_space(line.front())) {
    line.remove_prefix(1);
  }

  if (line.empty()) {
    token = {};
    return false;
  }

  const std::size_t end = line.find_first_of(" \t\r\n");
  if (end == std::string_view::npos) {
    token = line;
    line = {};
    return true;
  }

  token = line.substr(0, end);
  line.remove_prefix(end);
  return true;
}

bool parse_int_token(std::string_view token, int& out) {
  if (token.empty()) {
    return false;
  }

  int value = 0;
  const char* first = token.data();
  const char* last = token.data() + token.size();
  const std::from_chars_result result = std::from_chars(first, last, value);
  if (result.ec != std::errc{} || result.ptr != last) {
    return false;
  }

  out = value;
  return true;
}

}  // namespace

bool is_empty_log_line(std::string_view line) {
  line = trim_line(line);
  return line.empty();
}

bool parse_line_view(std::string_view line, ParsedLogLineView& out) {
  line = trim_line(line);
  if (line.empty()) {
    return false;
  }

  std::string_view status_text;
  std::string_view latency_text;
  ParsedLogLineView parsed;

  if (!next_token(line, parsed.timestamp) || !next_token(line, parsed.ip) ||
      !next_token(line, parsed.method) || !next_token(line, parsed.path) ||
      !next_token(line, status_text) ||
      !next_token(line, latency_text)) {
    return false;
  }

  std::string_view extra;
  if (next_token(line, extra)) {
    return false;
  }

  if (!parse_int_token(status_text, parsed.status) || parsed.status < 100 ||
      parsed.status > 599) {
    return false;
  }

  if (!parse_int_token(latency_text, parsed.latency_ms) || parsed.latency_ms < 0) {
    return false;
  }

  out = parsed;
  return true;
}

bool parse_line(std::string_view line, LogEntry& out) {
  ParsedLogLineView parsed;
  if (!parse_line_view(line, parsed)) {
    return false;
  }

  out.timestamp.assign(parsed.timestamp);
  out.ip.assign(parsed.ip);
  out.method.assign(parsed.method);
  out.path.assign(parsed.path);
  out.status = parsed.status;
  out.latency_ms = parsed.latency_ms;
  return true;
}

LocalParseResult parse_range(std::string_view input, std::size_t begin, std::size_t end) {
  LocalParseResult result;
  if (begin > input.size()) {
    begin = input.size();
  }
  if (end > input.size()) {
    end = input.size();
  }
  if (begin >= end) {
    return result;
  }

  constexpr std::size_t estimated_bytes_per_line = 64;
  result.entries.reserve(((end - begin) / estimated_bytes_per_line) + 1);

  std::size_t line_begin = begin;
  while (line_begin < end) {
    const std::size_t newline = input.find('\n', line_begin);
    const std::size_t line_end = newline == std::string_view::npos || newline > end ? end : newline;
    const std::string_view line = input.substr(line_begin, line_end - line_begin);

    if (is_empty_log_line(line)) {
      ++result.empty_lines;
    } else {
      LogEntry entry;
      if (parse_line(line, entry)) {
        ++result.valid_lines;
        result.entries.push_back(std::move(entry));
      } else {
        ++result.invalid_lines;
      }
    }

    if (newline == std::string_view::npos || newline >= end) {
      break;
    }
    line_begin = newline + 1;
  }

  return result;
}

}  // namespace pll
