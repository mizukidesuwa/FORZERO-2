#pragma once

#include <cstddef>
#include <cstdint>

namespace forzero_lab {

struct HeapStats {
    std::size_t current_bytes = 0;
    std::size_t peak_bytes = 0;
    std::size_t alloc_count = 0;
    std::size_t free_count = 0;
    std::size_t total_allocated_bytes = 0;
};

// Scoped heap measurement for single-threaded benchmark calls.
// Captures C++ operator new/delete and any allocations routed through tracked_malloc/realloc/free.
class HeapScope {
public:
    HeapScope();
    ~HeapScope();
    HeapScope(const HeapScope&) = delete;
    HeapScope& operator=(const HeapScope&) = delete;

    HeapStats stats() const;
    std::size_t peak_bytes() const;

private:
    bool prev_active_ = false;
};

// C allocator hooks for libraries such as cgltf and yyjson.
void* tracked_malloc(void* user, std::size_t size);
void* tracked_realloc(void* user, void* ptr, std::size_t size);
void tracked_free(void* user, void* ptr);

} // namespace forzero_lab
