#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace pll {

class ThreadPool {
 public:
  explicit ThreadPool(std::size_t thread_count);
  ~ThreadPool();

  ThreadPool(const ThreadPool&) = delete;
  ThreadPool& operator=(const ThreadPool&) = delete;
  ThreadPool(ThreadPool&&) = delete;
  ThreadPool& operator=(ThreadPool&&) = delete;

  template <typename F>
  auto submit(F&& task) -> std::future<std::invoke_result_t<std::decay_t<F>&>> {
    using Task = std::decay_t<F>;
    using Result = std::invoke_result_t<Task&>;

    auto packaged_task = std::make_shared<std::packaged_task<Result()>>(std::forward<F>(task));
    auto future = packaged_task->get_future();

    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (shutdown_requested_) {
        throw std::runtime_error("ThreadPool has been shut down; cannot submit new tasks");
      }
      tasks_.push([packaged_task]() { (*packaged_task)(); });
    }

    condition_.notify_one();
    return future;
  }

  void shutdown();
  std::size_t worker_count() const noexcept;

 private:
  void worker_loop();

  std::vector<std::thread> workers_;
  std::queue<std::function<void()>> tasks_;
  mutable std::mutex mutex_;
  std::condition_variable condition_;
  bool shutdown_requested_{false};
};

}  // namespace pll
