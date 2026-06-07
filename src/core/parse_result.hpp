#pragma once

#include "core/log_entry.hpp"

#include <cstddef>
#include <utility>
#include <vector>

namespace pll {

struct ParseResult {
  bool ok{false};
};

struct LocalParseResult {
  std::vector<LogEntry> entries;
  std::size_t valid_lines{0};
  std::size_t invalid_lines{0};
  std::size_t empty_lines{0};

  void merge(LocalParseResult&& other) {
    valid_lines += other.valid_lines;
    invalid_lines += other.invalid_lines;
    empty_lines += other.empty_lines;

    if (!other.entries.empty()) {
      entries.reserve(entries.size() + other.entries.size());
      for (LogEntry& entry : other.entries) {
        entries.push_back(std::move(entry));
      }
    }
  }
};

}  // namespace pll
