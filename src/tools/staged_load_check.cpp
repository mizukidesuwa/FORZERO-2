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
    std::cout << "cancel, worker failure, upload failure, supersession, retry and retirement passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
