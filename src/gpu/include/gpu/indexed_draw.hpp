#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <vector>

namespace forzero::gpu {

struct IndexedDraw {
    std::uint32_t first, count, base;
    bool operator==(const IndexedDraw&) const = default;
};

// One ordered stream of validated triangle-list ranges for a single mesh.
// Keep base-vertex pages separate even when the index ranges are adjacent.
template<class Emit>
class IndexedRuns {
public:
    explicit IndexedRuns(Emit emit) : emit_(emit) {}

    void append(std::uint32_t first, std::uint32_t count, std::uint32_t base = 0) {
        if (!count) return;
        if (run_.count && (run_.base != base || std::uint64_t(run_.first) + run_.count != first ||
                           count > UINT32_MAX - run_.count)) flush();
        if (!run_.count) run_ = {first, count, base};
        else run_.count += count;
    }
    void flush() {
        if (run_.count) emit_(run_);
        run_.count = 0;
    }

private:
    Emit emit_;
    IndexedDraw run_{};
};

// Consecutive ranges keep index order and base vertices intact. The caller
// supplies the same conservative bounds test for groups and leaves. Rebuild
// after changing the chunk geometry. Small meshes take the linear path.
template<class Point>
class IndexedGroups {
public:
    struct Bounds { Point aabb_min, aabb_max; };
    static constexpr std::size_t width = 8;

    void build(const auto& chunks) {
        groups_.clear();
        if (chunks.size() < 4 * width) return;
        groups_.reserve((chunks.size() + width - 1) / width);
        for (std::size_t i = 0; i < chunks.size(); i += width) {
            auto lo = chunks[i].aabb_min, hi = chunks[i].aabb_max;
            const auto end = std::min(i + width, chunks.size());
            for (auto j = i + 1; j < end; ++j) {
                const auto& c = chunks[j];
                lo.x = std::min(lo.x, c.aabb_min.x);
                lo.y = std::min(lo.y, c.aabb_min.y);
                lo.z = std::min(lo.z, c.aabb_min.z);
                hi.x = std::max(hi.x, c.aabb_max.x);
                hi.y = std::max(hi.y, c.aabb_max.y);
                hi.z = std::max(hi.z, c.aabb_max.z);
            }
            groups_.push_back({lo, hi});
        }
    }
    void visit(const auto& chunks, auto&& visible, auto&& emit) const {
        if (groups_.empty()) {
            for (const auto& c : chunks) if (visible(c)) emit(c);
            return;
        }
        std::size_t start = 0;
        for (const auto& group : groups_) {
            if (visible(group)) {
                const auto end = std::min(start + width, chunks.size());
                for (auto i = start; i < end; ++i)
                    if (visible(chunks[i])) emit(chunks[i]);
            }
            start += width;
        }
    }

private:
    std::vector<Bounds> groups_;
};

// Callers supply the visibility and LOD tests for their own chunk bounds.
// Unpartitioned meshes are submitted whole after any caller-side culling.
// The single-pass form can feed a command encoder directly.
template<class Groups = std::nullptr_t>
inline void indexed_draws(std::uint32_t index_count, const auto& chunks,
                          auto visible, auto use_far, auto emit, const Groups& groups = nullptr) {
    IndexedRuns runs(emit);
    if (chunks.empty()) runs.append(0, index_count);
    const auto draw = [&](const auto& chunk) {
        if (chunk.far_index_count && use_far(chunk))
            runs.append(chunk.far_first_index, chunk.far_index_count, chunk.base_vertex);
        else
            runs.append(chunk.first_index, chunk.index_count, chunk.base_vertex);
    };
    if constexpr (std::is_same_v<Groups, std::nullptr_t>) {
        for (const auto& chunk : chunks) if (visible(chunk)) draw(chunk);
    } else groups.visit(chunks, visible, draw);
    runs.flush();
}

// Rebuild once per view and replay by mesh ordinal across compatible passes.
// Only offsets and draw arguments are retained. Read spans after the final
// add() and before the next modification. clear() keeps the allocation.
class IndexedDrawList {
public:
    void clear() {
        draws_.clear();
        ends_.clear();
    }
    template<class Groups = std::nullptr_t>
    void add(std::uint32_t index_count, const auto& chunks, auto visible, auto use_far, const Groups& groups = nullptr) {
        indexed_draws(index_count, chunks, visible, use_far,
                      [this](IndexedDraw draw) { draws_.push_back(draw); }, groups);
        ends_.push_back(draws_.size());
    }
    std::size_t size() const { return ends_.size(); }
    std::span<const IndexedDraw> operator[](std::size_t mesh) const {
        const auto begin = mesh ? ends_[mesh - 1] : 0;
        return std::span<const IndexedDraw>(draws_).subspan(begin, ends_[mesh] - begin);
    }

private:
    std::vector<IndexedDraw> draws_;
    std::vector<std::size_t> ends_;
};

} // namespace forzero::gpu
