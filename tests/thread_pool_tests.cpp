#include "threading/thread_pool.hpp"

#include <atomic>
#include <future>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

}  // namespace

void run_thread_pool_tests() {
  {
    pll::ThreadPool pool(3);
    require(pool.worker_count() == 3, "thread pool worker count mismatch");
  }

  {
    pll::ThreadPool pool(0);
    require(pool.worker_count() == 1, "thread pool should coerce zero workers to one");
  }

  {
    constexpr int task_count = 128;
    pll::ThreadPool pool(4);
    std::vector<std::atomic<int>> executions(task_count);
    for (std::atomic<int>& count : executions) {
      count.store(0);
    }

    std::vector<std::future<void>> futures;
    futures.reserve(task_count);
    for (int index = 0; index < task_count; ++index) {
      futures.push_back(pool.submit([&executions, index]() {
        executions[index].fetch_add(1);
      }));
    }

    for (std::future<void>& future : futures) {
      future.get();
    }

    for (int index = 0; index < task_count; ++index) {
      require(executions[index].load() == 1, "task did not execute exactly once");
    }
  }

  {
    pll::ThreadPool pool(2);
    auto future = pool.submit([]() { return 42; });
    require(future.get() == 42, "future returned unexpected value");
  }

  {
    pll::ThreadPool pool(2);
    auto future = pool.submit([]() -> int {
      throw std::runtime_error("task exploded");
    });

    bool propagated = false;
    try {
      static_cast<void>(future.get());
    } catch (const std::runtime_error& error) {
      propagated = std::string(error.what()).find("task exploded") != std::string::npos;
    }
    require(propagated, "task exception did not propagate through future");
  }

  {
    constexpr int task_count = 64;
    std::atomic<int> completed{0};
    {
      pll::ThreadPool pool(4);
      for (int index = 0; index < task_count; ++index) {
        pool.submit([&completed]() {
          completed.fetch_add(1);
        });
      }
    }
    require(completed.load() == task_count, "destructor did not join after draining tasks");
  }

  {
    pll::ThreadPool pool(2);
    auto future = pool.submit([]() { return 7; });
    pool.shutdown();
    pool.shutdown();
    require(future.get() == 7, "shutdown did not drain submitted task");
  }

  {
    pll::ThreadPool pool(1);
    pool.shutdown();

    bool rejected = false;
    try {
      auto future = pool.submit([]() {});
      static_cast<void>(future);
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find("shut down") != std::string::npos;
    }
    require(rejected, "submitting after shutdown should throw a clear exception");
  }
}
