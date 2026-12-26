#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

class ThreadPool {
public:
    explicit ThreadPool(size_t n = std::thread::hardware_concurrency()) {
        if (!n) n = 1;
        workers_.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            workers_.emplace_back([this] { run(); });
        }
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& w : workers_) w.join();
    }

    template <class F, class... A>
    auto push(F&& f, A&&... a) -> std::future<std::invoke_result_t<F, A...>> {
        using R = std::invoke_result_t<F, A...>;
        auto task = std::make_shared<std::packaged_task<R()>>(
            [fn = std::forward<F>(f), args = std::make_tuple(std::forward<A>(a)...)]() mutable {
                return std::apply(std::move(fn), std::move(args));
            });
        auto fut = task->get_future();
        {
            std::lock_guard<std::mutex> lk(mtx_);
            if (stop_) throw std::runtime_error("pool stopped");
            q_.emplace([task] { (*task)(); });
        }
        cv_.notify_one();
        return fut;
    }

private:
    void run() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lk(mtx_);
                cv_.wait(lk, [this] { return stop_ || !q_.empty(); });
                if (stop_ && q_.empty()) return;
                job = std::move(q_.front());
                q_.pop();
            }
            job();
        }
    }

    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> q_;
    std::mutex mtx_;
    std::condition_variable cv_;
    bool stop_ = false;
};

static bool is_prime(uint32_t x) {
    if (x < 2) return false;
    if (x % 2 == 0) return x == 2;
    for (uint32_t d = 3; d * d <= x; d += 2) {
        if (x % d == 0) return false;
    }
    return true;
}

int main() {
    constexpr uint32_t N = 1000000;
    constexpr uint32_t CHUNK = 50000;

    auto t0 = std::chrono::steady_clock::now();
    ThreadPool pool;
    std::vector<std::future<uint64_t>> futs;

    for (uint32_t lo = 2; lo < N; lo += CHUNK) {
        uint32_t hi = std::min(lo + CHUNK, N);
        futs.push_back(pool.push([lo, hi]() -> uint64_t {
            uint64_t cnt = 0;
            for (uint32_t x = lo; x < hi; ++x) cnt += is_prime(x);
            return cnt;
        }));
    }

    uint64_t total = 0;
    for (auto& f : futs) total += f.get();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();

    std::cout << "primes < " << N << ": " << total << " (" << ms << " ms)\n";
    return 0;
}