#include "render/transfer_bake.hpp"
#include "core/atomic_file.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <numeric>
#include <thread>

namespace forzero {
namespace {
using transfer_file::Solver;
using transfer_file::coord;
// One active and one completed volume. Bound the copied inputs, per-page
// scratch and result memory regardless of a player map's overall dimensions.
constexpr std::size_t max_job_pages=512;

namespace fs=std::filesystem;

// The slot number is only a space bound. A hit always requires the full FZTR
// identity and checksum. Collisions replace disposable data, never map files.
fs::path slot_path(const fs::path& root,std::uint32_t crc) {
    if(root.empty()) return {};
    return root/("v"+std::to_string(transfer_file::version)+"-"+std::to_string(crc%16)+".fztr");
}

void publish(const fs::path& slot,const transfer_file::Bytes& bytes) noexcept {
    if(slot.empty()) return;
    try {
        const auto root=slot.parent_path();
        fs::create_directories(root);
        if(!fs::is_directory(fs::symlink_status(root))) return;
        // AtomicFile requires a single writer. Concurrent clients may skip
        // this optional write and continue with their own in-memory solution.
        auto lock=slot;
        lock+=".lock";
        if(!fs::create_directory(lock)) return;
        struct Unlock {
            const fs::path& lock;
            ~Unlock() {std::error_code ec;fs::remove(lock,ec);}
        } unlock{lock};
        auto status=fs::symlink_status(slot);
        if(status.type()!=fs::file_type::not_found && !fs::is_regular_file(status)) return;
        AtomicFile out(slot);
        out.stream().write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        if(!out.commit()) return;
    } catch(const std::exception&) {
        // A read-only/full cache does not invalidate a completed solution.
    }
}

struct Solution {
    std::string map,revision;
    std::uint32_t crc{};
    std::unique_ptr<Solver> solver;
    transfer_file::Bytes bytes;
};
}

struct TransferQueue::State {
    std::thread worker;
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic_bool done{false};
    std::chrono::steady_clock::time_point last_frame{};
    bool stop=false,run=false;
    Vec3 focus{};
    Solution previous,next;
    TransferCache ready;
    fs::path slot;

    void process(std::vector<std::uint64_t> keys,std::vector<std::uint32_t> words) {
        std::vector<std::size_t> remaining(keys.size());
        std::iota(remaining.begin(),remaining.end(),0);
        while(!remaining.empty()) {
            Vec3 centre;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock,[&] {return stop || run;});
                if(stop) return;
                centre=focus;
                run=false; // No catch-up bursts after a slow frame or resume.
            }
            if(!next.solver) {
                next.solver=std::make_unique<Solver>(std::move(keys),words);
                std::vector<std::uint32_t>{}.swap(words);
            }
            const auto& source=next.solver->keys();
            auto distance=[&](std::size_t p) {
                auto k=source[p];
                double x=(coord(k,0)+4)*4-centre.x,y=(coord(k,32)+4)*4-centre.y,z=(coord(k,16)+4)*4-centre.z;
                return x*x+y*y+z*z;
            };
            auto best=std::min_element(remaining.begin(),remaining.end(),[&](auto a,auto b) {
                return distance(a)<distance(b);
            });
            auto p=*best;
            *best=remaining.back();
            remaining.pop_back();
            if(!previous.solver || !next.solver->reuse(p,*previous.solver)) next.solver->solve(p);
        }
        next.bytes=next.solver->encode(next.map,next.revision,next.crc);
        // Validate and unpack off the render thread. Only publish a complete grid.
        ready.decode(next.bytes,next.map,next.revision,next.crc);
        if(!ready.valid()) {next={}; return;}
        publish(slot,next.bytes);
    }
};

TransferQueue::TransferQueue()=default;
TransferQueue::~TransferQueue() {cancel();}

void TransferQueue::cancel() {
    if(!state_ || !state_->worker.joinable()) return;
    auto& s=*state_;
    {
        std::lock_guard lock(s.mutex);
        s.stop=true;
    }
    s.wake.notify_one();
    s.worker.join();
    if(!s.next.bytes.empty()) s.previous=std::move(s.next);
    s.next={};
    s.ready={};
}

void TransferQueue::load(TransferCache& cache,const std::string& map,const std::string& revision,
                         std::uint32_t crc,const RadianceGrid& source) {
    cancel();
    if(source.preview_transfer.empty()) {
        cache.load(map,revision,crc);
        return;
    }
    cache.load_file(source.preview_transfer,map,revision,crc);
    if(cache.status()!=TransferCache::Status::Missing) return;
    if(!state_) state_=std::make_unique<State>();
    auto& s=*state_;
    auto& saved=s.previous;
    if(!saved.bytes.empty() && saved.map==map && saved.revision==revision && saved.crc==crc) {
        cache.decode(saved.bytes,map,revision,crc);
        return;
    }
    if(!source.valid() || source.words().empty() || map.empty() || map.size()>32 ||
       revision.empty() || revision.size()>32) return;
    auto keys=source.page_keys();
    if(keys.size()>max_job_pages) return;
    s.slot=slot_path(storage_,crc);
    std::error_code ec;
    if(!s.slot.empty() && fs::is_directory(fs::symlink_status(storage_,ec))) {
        cache.load_file(s.slot,map,revision,crc,max_job_pages);
        if(cache.valid()) return;
        // A corrupt/evicted local entry is a cache miss. A supplied sidecar
        // has its own status and is never overwritten or masked by this path.
        cache={};
    }
    s.next={map,revision,crc,nullptr,{}};
    s.stop=s.run=false;
    s.last_frame={};
    s.done=false;
    // The thread owns all source bytes. Never borrow map or device pointers.
    s.worker=std::thread([&s,keys=std::move(keys),words=source.words()]() mutable {
        try {
            s.process(std::move(keys),std::move(words));
        } catch(...) {
            // Optional lighting must not terminate a ride on resource failure.
            s.next={};
        }
        s.done=true;
    });
}

bool TransferQueue::pending() const {
    return state_ && state_->worker.joinable() && !state_->done.load(std::memory_order_relaxed);
}

bool TransferQueue::prepared() const {
    return state_ && state_->worker.joinable() && state_->done.load() && state_->ready.valid() && !state_->next.bytes.empty();
}

bool TransferQueue::adopt_on_cut(TransferCache& cache,const std::string& map,const std::string& revision,
                                 std::uint32_t crc,double speed) {
    if(!(std::abs(speed)<40./3.6) || cache.status()!=TransferCache::Status::Missing || !prepared()) return false;
    auto& s=*state_;
    if(s.next.map!=map || s.next.revision!=revision || s.next.crc!=crc) return false;
    cache=std::move(s.ready);
    s.ready={};
    return true;
}

void TransferQueue::trim() {
    cancel();
    state_.reset();
}

void TransferQueue::advance(Vec3 position,double heading,double speed) {
    if(!pending()) return;
    auto& s=*state_;
    const auto now=std::chrono::steady_clock::now();
    const bool spare=now-s.last_frame<std::chrono::milliseconds(24);
    s.last_frame=now;
    {
        std::lock_guard lock(s.mutex);
        s.run=spare && std::abs(speed)<40./3.6;
        if(!s.run) return;
        s.focus={position.x+std::cos(heading)*16,position.y,position.z+std::sin(heading)*16};
    }
    s.wake.notify_one();
}
} // namespace forzero
