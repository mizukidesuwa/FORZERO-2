#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace forzero {

enum class AsyncLoadState { Idle, Loading, Ready, Cancelled, Failed };

// Single owner thread starts, advances, takes, retires and shuts down.
// One lazy worker builds candidates and releases retired inputs. Observers
// may inspect progress or call cancel().
// No live object is replaced here, even on successful completion.
template<class T>
class StagedLoad {
public:
    struct Diagnostics {
        AsyncLoadState state;
        std::uint64_t generation;
        unsigned advances;
        std::string target, error;
    };

    StagedLoad() = default;
    StagedLoad(const StagedLoad&) = delete;
    StagedLoad& operator=(const StagedLoad&) = delete;
    ~StagedLoad() { cancel_and_wait(); }

    template<class Build>
    void start(std::string target, bool staged, Build build) {
        cancel();
        wait_idle();
        const auto token = std::make_shared<std::atomic_bool>(false);
        std::uint64_t id;
        {
            std::lock_guard lock(mutex_);
            id = ++generation_;
            token_ = token;
            target_ = std::move(target);
            error_.clear();
            advances_ = 0;
            state_ = AsyncLoadState::Loading;
        }
        try {
            submit([this, token, id, staged, build=std::move(build)]() mutable {
                try {
                    auto next = build(std::as_const(*token));
                    std::lock_guard lock(mutex_);
                    if (id != generation_ || token->load(std::memory_order_relaxed)) return;
                    if (!next) {
                        fail("No resource returned");
                        return;
                    }
                    candidate_ = std::move(next);
                    if (!staged) state_ = AsyncLoadState::Ready;
                } catch (const std::exception& e) {
                    std::lock_guard lock(mutex_);
                    if (id == generation_) fail(e.what());
                }
            });
        } catch (const std::exception& e) {
            std::lock_guard lock(mutex_);
            if (id == generation_) fail(e.what());
        }
    }

    void cancel() {
        std::lock_guard lock(mutex_);
        if (token_) token_->store(true, std::memory_order_relaxed);
        ++generation_;
        candidate_.reset();
        if (state_ == AsyncLoadState::Failed) state_ = AsyncLoadState::Idle;
        if (state_ == AsyncLoadState::Loading || state_ == AsyncLoadState::Ready)
            state_ = AsyncLoadState::Cancelled;
    }

    void cancel_and_wait() {
        cancel();
        if (!worker_.joinable()) return;
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        changed_.notify_all();
        worker_.join();
    }

    // The step must not call back into this loader. Cancellation cannot
    // destroy the candidate while the owner is advancing its upload.
    template<class Step>
    AsyncLoadState advance(Step step) {
        std::lock_guard lock(mutex_);
        if (state_ == AsyncLoadState::Loading && candidate_) {
            ++advances_;
            try {
                if (step(*candidate_)) state_ = AsyncLoadState::Ready;
            } catch (const std::exception& e) {
                fail(e.what());
            }
        }
        return state_;
    }

    AsyncLoadState state() const {
        std::lock_guard lock(mutex_);
        return state_;
    }

    Diagnostics diagnostics() const {
        std::lock_guard lock(mutex_);
        return {state_, generation_, advances_, target_, error_};
    }

    std::unique_ptr<T> take_ready() {
        std::lock_guard lock(mutex_);
        if (state_ != AsyncLoadState::Ready) return {};
        state_ = AsyncLoadState::Idle;
        return std::move(candidate_);
    }

    // Only after take_ready. Release immutable inputs on the worker so
    // expensive unmapping does not stall the first frame of the new scene.
    template<class... Sources>
    void retire(Sources&&... sources) {
        wait_idle();
        try {
            submit([...owned=std::forward<Sources>(sources)] { ((void)owned, ...); });
        } catch (const std::exception&) {
            // The moved values or their original owner release them locally.
        }
    }

private:
    mutable std::mutex mutex_;
    AsyncLoadState state_ = AsyncLoadState::Idle;
    std::string target_, error_;
    std::unique_ptr<T> candidate_;
    std::shared_ptr<std::atomic_bool> token_;
    std::thread worker_;
    std::uint64_t generation_ = 0;
    unsigned advances_ = 0;

    // One move-only job at a time. The owner drains the preceding job
    // before submitting another so old map inputs cannot accumulate.
    struct Job {
        virtual ~Job() = default;
        virtual void run() = 0;
    };
    std::unique_ptr<Job> pending_;
    std::condition_variable changed_;
    bool busy_ = false, stopping_ = false;

    template<class F>
    void submit(F job) {
        struct Task final : Job {
            F fn;
            explicit Task(F&& f) : fn(std::move(f)) {}
            void run() override { fn(); }
        };
        auto task = std::make_unique<Task>(std::move(job));
        std::lock_guard lock(mutex_);
        if (!worker_.joinable()) {
            stopping_ = false;
            worker_ = std::thread([this] { run_worker(); });
        }
        pending_ = std::move(task);
        busy_ = true;
        changed_.notify_all();
    }

    void run_worker() {
        std::unique_lock lock(mutex_);
        for (;;) {
            changed_.wait(lock, [&] { return stopping_ || pending_; });
            if (!pending_) return;
            {
                auto task = std::move(pending_);
                lock.unlock();
                task->run();
                // Destroy all captures outside the lock, before publishing idle.
            }
            lock.lock();
            busy_ = false;
            changed_.notify_all();
        }
    }

    void wait_idle() {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [&] { return !busy_; });
    }

    void fail(const char* error) {
        error_ = error;
        candidate_.reset();
        state_ = AsyncLoadState::Failed;
    }
};

} // namespace forzero
