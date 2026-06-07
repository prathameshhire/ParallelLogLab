#include "core/json_writer.hpp"
#include "threading/parallel_analyzer.hpp"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <string_view>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#define PLL_WASM_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define PLL_WASM_EXPORT
#endif

namespace {

std::string escape_json_string(std::string_view value) {
  std::string escaped;
  escaped.reserve(value.size());

  for (unsigned char ch : value) {
    switch (ch) {
      case '"':
        escaped += "\\\"";
        break;
      case '\\':
        escaped += "\\\\";
        break;
      case '\b':
        escaped += "\\b";
        break;
      case '\f':
        escaped += "\\f";
        break;
      case '\n':
        escaped += "\\n";
        break;
      case '\r':
        escaped += "\\r";
        break;
      case '\t':
        escaped += "\\t";
        break;
      default:
        if (ch < 0x20) {
          constexpr char kHex[] = "0123456789abcdef";
          escaped += "\\u00";
          escaped.push_back(kHex[(ch >> 4) & 0x0f]);
          escaped.push_back(kHex[ch & 0x0f]);
        } else {
          escaped.push_back(static_cast<char>(ch));
        }
        break;
    }
  }

  return escaped;
}

const char* copy_to_c_string(const std::string& value) {
  void* memory = std::malloc(value.size() + 1);
  if (memory == nullptr) {
    return nullptr;
  }

  std::memcpy(memory, value.c_str(), value.size() + 1);
  return static_cast<const char*>(memory);
}

std::string error_json(std::string_view message) {
  return "{\"ok\":false,\"error\":\"" + escape_json_string(message) + "\"}";
}

}  // namespace

extern "C" {

PLL_WASM_EXPORT const char* pll_analyze_json(const char* input, int thread_count) {
  try {
    if (input == nullptr) {
      return copy_to_c_string(error_json("input must not be null"));
    }

    const std::size_t normalized_thread_count =
        thread_count <= 0 ? std::size_t{1} : static_cast<std::size_t>(thread_count);
    const std::string_view input_view(input, std::strlen(input));
    const pll::AnalysisResult result = pll::analyze_parallel(input_view, normalized_thread_count);
    return copy_to_c_string("{\"ok\":true,\"result\":" + pll::to_json(result) + "}");
  } catch (const std::exception& error) {
    return copy_to_c_string(error_json(error.what()));
  } catch (...) {
    return copy_to_c_string(error_json("unknown error"));
  }
}

PLL_WASM_EXPORT void pll_free_string(const char* ptr) {
  std::free(const_cast<char*>(ptr));
}

}  // extern "C"
