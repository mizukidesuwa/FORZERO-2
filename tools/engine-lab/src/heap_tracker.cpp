#include "heap_tracker.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>

#ifdef _WIN32
#include <malloc.h>
#endif

namespace forzero_lab {
namespace {

struct Header {
    std::size_t magic;
    std::size_t size;
};

constexpr std::size_t kMagic = 0x465A4C4142484541ULL; // "FZLABHEA"
constexpr std::size_t kHeaderSize = (sizeof(Header) + alignof(std::max_align_t) - 1) & ~(alignof(std::max_align_t) - 1);

thread_local bool g_active = false;
thread_local HeapStats g_stats{};

inline void record_alloc(std::size_t size) noexcept {
    if (!g_active) return;
    g_stats.current_bytes += size;
    g_stats.peak_bytes = std::max(g_stats.peak_bytes, g_stats.current_bytes);
    g_stats.total_allocated_bytes += size;
    ++g_stats.alloc_count;
}

inline void record_free(std::size_t size) noexcept {
    if (!g_active) return;
    if (size <= g_stats.current_bytes) g_stats.current_bytes -= size;
    else g_stats.current_bytes = 0;
    ++g_stats.free_count;
}

inline std::size_t query_malloc_size(void* ptr) noexcept {
    if (!ptr) return 0;
#ifdef _WIN32
    return _msize(ptr);
#else
    return 0;
#endif
}

// Header-tagged allocator used strictly for C allocator callbacks (cgltf/yyjson).
// Never mixed with raw std::malloc/operator new pointers.
void* c_alloc_raw(std::size_t size) noexcept {
    const std::size_t req = size == 0 ? 1 : size;
    void* raw = std::malloc(kHeaderSize + req);
    if (!raw) return nullptr;
    auto* h = static_cast<Header*>(raw);
    h->magic = kMagic;
    h->size = req;
    record_alloc(req);
    return static_cast<unsigned char*>(raw) + kHeaderSize;
}

void c_free_raw(void* ptr) noexcept {
    if (!ptr) return;
    auto* raw = static_cast<unsigned char*>(ptr) - kHeaderSize;
    auto* h = reinterpret_cast<Header*>(raw);
    const std::size_t sz = (h->magic == kMagic) ? h->size : 0;
    h->magic = 0;
    record_free(sz);
    std::free(raw);
}

void* c_realloc_raw(void* ptr, std::size_t new_size) noexcept {
    if (!ptr) return c_alloc_raw(new_size);
    if (new_size == 0) {
        c_free_raw(ptr);
        return nullptr;
    }
    auto* old_raw = static_cast<unsigned char*>(ptr) - kHeaderSize;
    auto* old_h = reinterpret_cast<Header*>(old_raw);
    const std::size_t old_size = (old_h->magic == kMagic) ? old_h->size : 0;
    void* new_ptr = c_alloc_raw(new_size);
    if (!new_ptr) return nullptr;
    std::memcpy(new_ptr, ptr, std::min(old_size, new_size));
    c_free_raw(ptr);
    return new_ptr;
}

void* cpp_alloc_raw(std::size_t size) noexcept {
    const std::size_t req = size == 0 ? 1 : size;
    void* p = std::malloc(req);
    if (p) record_alloc(req);
    return p;
}

void cpp_free_raw(void* ptr, std::size_t known_size = 0) noexcept {
    if (!ptr) return;
    const std::size_t sz = known_size > 0 ? known_size : query_malloc_size(ptr);
    record_free(sz);
    std::free(ptr);
}

} // namespace

HeapScope::HeapScope() : prev_active_(g_active) {
    g_stats = HeapStats{};
    g_active = true;
}

HeapScope::~HeapScope() {
    g_active = prev_active_;
}

HeapStats HeapScope::stats() const {
    return g_stats;
}

std::size_t HeapScope::peak_bytes() const {
    return g_stats.peak_bytes;
}

void* tracked_malloc(void*, std::size_t size) {
    return c_alloc_raw(size);
}

void* tracked_realloc(void*, void* ptr, std::size_t size) {
    return c_realloc_raw(ptr, size);
}

void tracked_free(void*, void* ptr) {
    c_free_raw(ptr);
}

} // namespace forzero_lab

void* operator new(std::size_t size) {
    void* p = forzero_lab::cpp_alloc_raw(size);
    if (!p) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t size) {
    void* p = forzero_lab::cpp_alloc_raw(size);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* ptr) noexcept {
    forzero_lab::cpp_free_raw(ptr);
}

void operator delete[](void* ptr) noexcept {
    forzero_lab::cpp_free_raw(ptr);
}

void operator delete(void* ptr, std::size_t sz) noexcept {
    forzero_lab::cpp_free_raw(ptr, sz);
}

void operator delete[](void* ptr, std::size_t sz) noexcept {
    forzero_lab::cpp_free_raw(ptr, sz);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    return forzero_lab::cpp_alloc_raw(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    return forzero_lab::cpp_alloc_raw(size);
}

void operator delete(void* ptr, const std::nothrow_t&) noexcept {
    forzero_lab::cpp_free_raw(ptr);
}

void operator delete[](void* ptr, const std::nothrow_t&) noexcept {
    forzero_lab::cpp_free_raw(ptr);
}

#ifdef _WIN32
void* operator new(std::size_t size, std::align_val_t al) {
    const std::size_t a = static_cast<std::size_t>(al);
    const std::size_t req = size == 0 ? 1 : size;
    void* p = _aligned_malloc(req, a);
    if (!p) throw std::bad_alloc();
    forzero_lab::record_alloc(req);
    return p;
}

void* operator new[](std::size_t size, std::align_val_t al) {
    const std::size_t a = static_cast<std::size_t>(al);
    const std::size_t req = size == 0 ? 1 : size;
    void* p = _aligned_malloc(req, a);
    if (!p) throw std::bad_alloc();
    forzero_lab::record_alloc(req);
    return p;
}

void operator delete(void* ptr, std::align_val_t al) noexcept {
    if (!ptr) return;
    forzero_lab::record_free(_aligned_msize(ptr, static_cast<std::size_t>(al), 0));
    _aligned_free(ptr);
}

void operator delete[](void* ptr, std::align_val_t al) noexcept {
    if (!ptr) return;
    forzero_lab::record_free(_aligned_msize(ptr, static_cast<std::size_t>(al), 0));
    _aligned_free(ptr);
}

void operator delete(void* ptr, std::size_t sz, std::align_val_t) noexcept {
    if (!ptr) return;
    forzero_lab::record_free(sz);
    _aligned_free(ptr);
}

void operator delete[](void* ptr, std::size_t sz, std::align_val_t) noexcept {
    if (!ptr) return;
    forzero_lab::record_free(sz);
    _aligned_free(ptr);
}
#endif
