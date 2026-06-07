#include "threading/thread_pool.hpp"

#include <algorithm>

namespace pll {

ThreadPool::ThreadPool(std::size_t thread_count) {
  const std::size_t worker_count = std::max<std::size_t>(1, thread_count);
  workers_.reserve(worker_count);

  try {
    for (std::size_t index = 0; index < worker_count; ++index) {
      workers_.emplace_back([this]() { worker_loop(); });
    }
  } catch (...) {
    shutdown();
    throw;
  }
}

ThreadPool::~ThreadPool() {
  shutdown();
}

void ThreadPool::shutdown() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    shutdown_requested_ = true;
  }

  condition_.notify_all();

  const std::thread::id current_thread = std::this_thread::get_id();
  for (std::thread& worker : workers_) {
    if (worker.joinable() && worker.get_id() != current_thread) {
      worker.join();
    }
  }
}

std::size_t ThreadPool::worker_count() const noexcept {
  return workers_.size();
}

void ThreadPool::worker_loop() {
  for (;;) {
    std::function<void()> task;

    {
      std::unique_lock<std::mutex> lock(mutex_);
      condition_.wait(lock, [this]() { return shutdown_requested_ || !tasks_.empty(); });

      if (shutdown_requested_ && tasks_.empty()) {
        return;
      }

      task = std::move(tasks_.front());
      tasks_.pop();
    }

    task();
  }
}

}  // namespace pll
