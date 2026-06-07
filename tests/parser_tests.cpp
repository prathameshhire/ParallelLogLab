#include "core/log_parser.hpp"

#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void require_parse_fails(const std::string& line, const char* message) {
  pll::LogEntry entry;
  require(!pll::parse_line(line, entry), message);
}

}  // namespace

void run_parser_tests() {
  pll::LogEntry entry;
  require(pll::parse_line("2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 200 34", entry),
          "expected valid line to parse");
  require(entry.timestamp == "2026-06-06T10:15:22Z", "timestamp mismatch");
  require(entry.ip == "192.168.1.4", "ip mismatch");
  require(entry.method == "GET", "method mismatch");
  require(entry.path == "/api/users", "path mismatch");
  require(entry.status == 200, "status mismatch");
  require(entry.latency_ms == 34, "latency mismatch");

  pll::LogEntry crlf_entry;
  require(pll::parse_line("2026-06-06T10:15:22Z 192.168.1.4 POST /api/users 201 8\r",
                          crlf_entry),
          "expected CRLF line body to parse");
  require(crlf_entry.method == "POST", "CRLF method mismatch");
  require(crlf_entry.status == 201, "CRLF status mismatch");
  require(crlf_entry.latency_ms == 8, "CRLF latency mismatch");

  pll::LogEntry escaped_path_entry;
  require(pll::parse_line("2026-06-06T10:15:22Z 192.168.1.4 GET /api/quote\"slash\\ 200 13",
                          escaped_path_entry),
          "expected quote and backslash path token to parse");
  require(escaped_path_entry.path == "/api/quote\"slash\\",
          "quote and backslash path token mismatch");

  require_parse_fails("", "empty line should not parse as a log entry");
  require_parse_fails("2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 200",
                      "missing latency field should fail");
  require_parse_fails("2026-06-06T10:15:22Z 192.168.1.4 GET /api/users OK 34",
                      "non-numeric status should fail");
  require_parse_fails("2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 200 slow",
                      "non-numeric latency should fail");
  require_parse_fails("2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 200 -1",
                      "negative latency should fail");
  require_parse_fails("2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 99 34",
                      "status below 100 should fail");
  require_parse_fails("2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 600 34",
                      "status above 599 should fail");

  const std::string range_input =
      "2026-06-06T10:15:22Z 192.168.1.4 GET /api/users 200 34\n"
      "\n"
      "2026-06-06T10:15:23Z 192.168.1.5 GET /api/users 99 34\n"
      "\r\n"
      "2026-06-06T10:15:24Z 192.168.1.6 DELETE /api/users/1 204 9";
  const pll::LocalParseResult parsed = pll::parse_range(range_input, 0, range_input.size());
  require(parsed.valid_lines == 2, "range valid line count mismatch");
  require(parsed.invalid_lines == 1, "range invalid line count mismatch");
  require(parsed.empty_lines == 2, "range empty line count mismatch");
  require(parsed.entries.size() == 2, "range entry storage count mismatch");
  require(parsed.entries.back().method == "DELETE", "final line without newline did not parse");
  require(parsed.entries.back().status == 204, "final line status mismatch");
}
