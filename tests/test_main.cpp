#include <exception>
#include <iostream>

void run_parser_tests();
void run_analyzer_tests();
void run_thread_pool_tests();
void run_parallel_tests();

namespace {

int run_test(const char* name, void (*test)()) {
  try {
    test();
    std::cout << "[PASS] " << name << "\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << name << ": " << error.what() << "\n";
    return 1;
  } catch (...) {
    std::cerr << "[FAIL] " << name << ": unknown exception\n";
    return 1;
  }
}

}  // namespace

int main() {
  int failures = 0;
  failures += run_test("parser", run_parser_tests);
  failures += run_test("analyzer", run_analyzer_tests);
  failures += run_test("thread_pool", run_thread_pool_tests);
  failures += run_test("parallel", run_parallel_tests);
  return failures == 0 ? 0 : 1;
}
