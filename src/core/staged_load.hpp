#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace forzero {

enum class AsyncLoadState { Idle, Loading, Ready, Cancelled, Failed };

// Single owner thread starts, advances, takes and retires requests. A worker
// only builds a candidate. Progress and cancellation are safe from observers.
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
        cancel_and_wait();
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
            worker_ = std::thread([this, token, id, staged, build=std::move(build)]() mutable {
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
        join();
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
        join();
        try {
            worker_ = std::thread([](auto&&...) {}, std::forward<Sources>(sources)...);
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

    void join() { if (worker_.joinable()) worker_.join(); }
    void fail(const char* error) {
        error_ = error;
        candidate_.reset();
        state_ = AsyncLoadState::Failed;
    }
};

} // namespace forzero
