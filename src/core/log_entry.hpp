#pragma once

#include <string>

namespace pll {

struct LogEntry {
  std::string timestamp;
  std::string ip;
  std::string method;
  std::string path;
  int status{0};
  int latency_ms{0};
};

}  // namespace pll
