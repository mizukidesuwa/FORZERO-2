#include "gpu/indexed_draw.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

namespace {
struct Chunk {
    std::uint32_t first_index, index_count, far_first_index, far_index_count, base_vertex;
    int distance;
};
} // namespace

int main() {
    using namespace forzero::gpu;
    constexpr std::array chunks{
        Chunk{0, 6, 42, 3, 0, 10},   // Exactly at the near cutoff
        Chunk{6, 3, 0, 0, 0, 12},    // Missing far geometry
        Chunk{9, 3, 0, 0, 0, 21},    // Gap
        Chunk{12, 3, 0, 0, 0, 5},
        Chunk{15, 3, 0, 0, 48, 5},   // A new base vertex
        Chunk{18, 9, 45, 3, 48, 11},
        Chunk{27, 9, 48, 3, 48, 20},
        Chunk{36, 6, 0, 0, 48, 9}
    };
    constexpr std::array expected{
        IndexedDraw{0, 9, 0}, IndexedDraw{12, 3, 0}, IndexedDraw{15, 3, 48},
        IndexedDraw{45, 6, 48}, IndexedDraw{36, 6, 48}
    };
    unsigned tests = 0;
    auto visible = [&](const Chunk& c) { ++tests; return c.distance <= 20; };
    auto distant = [](const Chunk& c) { return c.distance > 10; };
    auto hidden = [](const Chunk&) { return false; };
    IndexedDrawList view;
    view.add(51, chunks, hidden, distant);
    view.add(51, chunks, visible, distant);
    view.add(51, chunks, hidden, distant);
    view.add(12, std::span<const Chunk>{}, visible, distant);
    view.add(0, std::span<const Chunk>{}, visible, distant);
    for (int pass = 0; pass < 2; ++pass) {
        if (view.size() != 5 || !view[0].empty() || !view[2].empty() || !view[4].empty() ||
            !std::ranges::equal(view[1], expected) || view[3].size() != 1 ||
            view[3][0] != IndexedDraw{0, 12, 0} || tests != chunks.size()) {
            std::fprintf(stderr, "Indexed draw list mismatch on pass %d\n", pass);
            return 1;
        }
    }

    // A separate view with LOD disabled must leave the main view intact.
    std::vector<IndexedDraw> streamed;
    indexed_draws(51, chunks, [](const Chunk&) { return true; }, hidden,
                  [&](IndexedDraw draw) { streamed.push_back(draw); });
    constexpr std::array near_only{IndexedDraw{0, 15, 0}, IndexedDraw{15, 27, 48}};
    if (!std::ranges::equal(streamed, near_only) || !std::ranges::equal(view[1], expected)) {
        std::fprintf(stderr, "Independent view mismatch\n");
        return 1;
    }
    view.clear();
    view.add(51, chunks, hidden, distant);
    if (view.size() != 1 || !view[0].empty()) {
        std::fprintf(stderr, "Stale indexed draws after a view change\n");
        return 1;
    }
    struct Point { double x, y, z; };
    struct Box : Chunk { Point aabb_min, aabb_max; };
    std::vector<Box> blocks;
    IndexedGroups<Point> groups;
    for (unsigned i = 0; i < 75; ++i) {
        const double x = double(i % 64);
        blocks.push_back({{3*i, 3, 225+3*i, 3, i<32 ? 0u : 2u, int(i)},
                          {x,-1,-x}, {x+1,1,1-x}});
    }
    groups.build(blocks);
    for (int x = -3; x <= 66; ++x) {
        int leaves = 0;
        const auto in_view = [&](const auto& box) {
            if constexpr (requires { box.first_index; }) ++leaves;
            return box.aabb_min.x <= x+2 && box.aabb_max.x >= x-2;
        };
        view.clear();
        view.add(450, blocks, in_view, distant);
        leaves = 0;
        view.add(450, blocks, in_view, distant, groups);
        if (leaves >= int(blocks.size()) || !std::ranges::equal(view[0],view[1])) {
            std::fprintf(stderr, "Group culling mismatch at %d\n",x);
            return 1;
        }
    }
    blocks.resize(1);
    groups.build(blocks);
    view.clear();
    view.add(6, blocks, [](const auto&) { return true; }, distant, groups);
    if (view[0].size()!=1 || view[0][0]!=IndexedDraw{0,3,0}) return 1;
    std::puts("Ordered indexed draws and depth/colour replay passed");
}
