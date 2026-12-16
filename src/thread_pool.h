#pragma once
#include <atomic>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

// Keeps threads alive between calls. The calling thread works too.
class ThreadPool {
public:
    explicit ThreadPool(unsigned n) {
        for (unsigned i = 1; i < n; ++i) workers_.emplace_back([this, i] { loop(i); });
    }
    ~ThreadPool() {
        { std::lock_guard<std::mutex> l(m_); stop_ = true; }
        start_.notify_all();
        for (auto& w : workers_) w.join();
    }
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    unsigned size() const { return unsigned(workers_.size()) + 1; }

    // Calls job(index, thread) for every index in [0, count), then returns.
    void parallel_for(size_t count, const std::function<void(size_t, unsigned)>& job) {
        if (workers_.empty() || count < 2) { // not worth waking anyone up
            for (size_t i = 0; i < count; ++i) job(i, 0);
            return;
        }
        {
            std::lock_guard<std::mutex> l(m_);
            job_ = &job; count_ = count; next_ = 0; busy_ = workers_.size(); ++generation_;
        }
        start_.notify_all();
        drain(0);
        std::unique_lock<std::mutex> l(m_);
        done_.wait(l, [this] { return busy_ == 0; });
        if (error_) { auto e = error_; error_ = nullptr; std::rethrow_exception(e); }
    }

private:
    void drain(unsigned id) {
        try {
            for (size_t i; (i = next_.fetch_add(1)) < count_;) (*job_)(i, id); // idle threads take the next index
        } catch (...) {
            std::lock_guard<std::mutex> l(m_);
            if (!error_) error_ = std::current_exception();
            next_ = count_;
        }
    }
    void loop(unsigned id) {
        for (uint64_t seen = 0;;) {
            {
                std::unique_lock<std::mutex> l(m_);
                start_.wait(l, [&] { return stop_ || generation_ != seen; });
                if (stop_) return;
                seen = generation_;
            }
            drain(id);
            std::lock_guard<std::mutex> l(m_);
            if (--busy_ == 0) done_.notify_one();
        }
    }
    std::vector<std::thread> workers_;
    std::mutex m_;
    std::condition_variable start_, done_;
    const std::function<void(size_t, unsigned)>* job_ = nullptr;
    std::atomic<size_t> next_{0};
    size_t count_ = 0, busy_ = 0;
    uint64_t generation_ = 0;
    bool stop_ = false;
    std::exception_ptr error_;
};
