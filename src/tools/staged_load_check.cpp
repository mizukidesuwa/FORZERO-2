#include "core/staged_load.hpp"
#include <chrono>
#include <iostream>

using namespace forzero;

int main() try {
    using State = AsyncLoadState;
    StagedLoad<int> load;
    const auto require = [](bool ok) {
        if (!ok) throw std::runtime_error("invalid publication or recovery");
    };
    auto until = [&](auto advance) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (advance() == State::Loading) {
            require(std::chrono::steady_clock::now() < end);
            std::this_thread::yield();
        }
    };
    int live = 1;
    auto prepare = [](const auto&) { return std::make_unique<int>(3); };
    load.start("cancel", false, [](const auto& cancel) {
        while (!cancel.load()) std::this_thread::yield();
        return std::make_unique<int>(2);
    });
    load.cancel_and_wait();
    require(load.state() == State::Cancelled && !load.take_ready());

    load.start("reject", false, [](const auto&) -> std::unique_ptr<int> {
        throw std::runtime_error("bad resource");
    });
    until([&] { return load.state(); });
    const auto failed = load.diagnostics();
    require(failed.state == State::Failed && failed.error == "bad resource" && !load.take_ready());

    load.start("partial", true, prepare);
    until([&] { return load.advance([](int& n) {
        if (++n == 5) throw std::runtime_error("upload failed");
        return false;
    }); });
    require(load.state() == State::Failed && load.diagnostics().advances == 2 && !load.take_ready());

    load.start("replaced", false, prepare);
    until([&] { return load.state(); });
    require(load.state() == State::Ready);
    load.start("retry", true, prepare);
    until([&] { return load.advance([](int& n) { return ++n >= 6; }); });
    const auto ready = load.diagnostics();
    require(live == 1 && ready.target == "retry" && ready.generation > failed.generation &&
            ready.state == State::Ready && ready.error.empty() && ready.advances == 3);
    auto next = load.take_ready();
    require(next && *next == 6 && !load.take_ready());
    live = *next;
    load.retire(std::move(next));
    require(load.state() == State::Idle && live == 6);
    load.cancel_and_wait();

    // Thread IDs may be recycled by the OS. Assign one serial per thread.
    std::atomic_int starts=0, retired=0, cancelled_count=0;
    auto serial=[&] {
        thread_local const int id=++starts;
        return id;
    };
    std::atomic_bool wrong_thread=false;
    {
        const auto owner=std::this_thread::get_id();
        StagedLoad<int> swaps;
        for (int i=0; i<64; ++i) {
            swaps.start("swap", false, [&, input=std::make_unique<int>(i)](const auto&) mutable {
                require(retired.load()==*input && serial()==1 && std::this_thread::get_id()!=owner);
                return std::move(input);
            });
            until([&] { return swaps.state(); });
            auto value=swaps.take_ready();
            require(value && *value==i);
            auto release=[&](int* p) {
                if (serial()!=1) wrong_thread=true;
                delete p;
                ++retired;
            };
            swaps.retire(std::unique_ptr<int,decltype(release)>(value.release(),release));
        }
        swaps.cancel_and_wait();
        require(retired==64 && starts==1 && !wrong_thread);

        // Explicit shutdown must allow reuse. Destruction cancels and drains
        // even if a superseding request has not entered its callback yet.
        auto cancelled=[&](const auto& cancel) {
            if (serial()!=2) wrong_thread=true;
            while (!cancel.load()) std::this_thread::yield();
            ++cancelled_count;
            return std::make_unique<int>(99);
        };
        swaps.start("superseded", false, cancelled);
        swaps.start("shutdown", false, cancelled);
    }
    require(starts==2 && cancelled_count==2 && !wrong_thread);
    std::cout << "cancel, worker failure, upload failure, supersession, retry, worker reuse and retirement passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
