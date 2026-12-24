#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace forzero {

// Cell contents are immutable after loading. Keep the exact insertion order:
// equal distances and overlapping road/deck candidates depend on it.
class CellIndex {
public:
    struct Bounds { int left,right,top,bottom; };

    static constexpr std::int64_t key(int x,int z) {
        return (std::int64_t(x)<<32) | std::uint32_t(z);
    }

    template<class BoundsFor>
    void build(std::size_t count,BoundsFor bounds_for) {
        *this={};
        if(!count) return;
        constexpr auto limit=std::numeric_limits<std::uint32_t>::max();
        if(count>limit) throw std::runtime_error("Too many spatial entries");
        std::vector<Bounds> boxes;
        boxes.reserve(count);
        std::uint64_t total=0;
        int xmax=std::numeric_limits<int>::min(),zmax=xmax;
        x0=z0=std::numeric_limits<int>::max();
        for(std::size_t i=0;i<count;++i) {
            auto b=bounds_for(i);
            boxes.push_back(b);
            const auto n=area(b);
            if(!n) continue;
            if(n>limit-total) throw std::runtime_error("Spatial index overflow");
            total+=n;
            x0=std::min(x0,b.left); z0=std::min(z0,b.top);
            xmax=std::max(xmax,b.right); zmax=std::max(zmax,b.bottom);
        }
        if(!total) return;
        const auto w=std::uint64_t(std::int64_t(xmax)-x0+1);
        const auto h=std::uint64_t(std::int64_t(zmax)-z0+1);
        // Distant, isolated geometry must not allocate the space in between.
        const auto budget=std::min<std::uint64_t>(limit-1,std::max<std::uint64_t>(65536,4*total));
        if(w>budget/h) {
            for(std::size_t i=0;i<count;++i) append(boxes[i],i);
            return;
        }
        width=std::uint32_t(w);
        height=std::uint32_t(h);
        offsets.resize(w*h+1);
        values.resize(total);
        for(const auto& b:boxes)
            each(b,[&](int x,int z){++offsets[slot(x,z)];});
        std::partial_sum(offsets.begin(),offsets.end(),offsets.begin());
        // Counts are now ends. Filling backwards makes them starts, without
        // another cursor array, and the last offset stays at values.size().
        for(std::size_t i=count;i-->0;)
            each(boxes[i],[&](int x,int z){values[--offsets[slot(x,z)]]=std::uint32_t(i);});
    }

    bool empty() const { return values.empty() && sparse.empty(); }
    std::span<const std::uint32_t> at(std::int64_t k) const {
        if(!sparse.empty()) {
            auto it=sparse.find(k);
            if(it!=sparse.end()) return it->second;
        }
        return dense(int(k>>32),int(k));
    }

    // User scenery replaces only the cells it touches. Clearing these
    // overrides restores the original map without rebuilding its index.
    void append(Bounds b,std::size_t index) {
        if(index>std::numeric_limits<std::uint32_t>::max()) throw std::runtime_error("Spatial entry overflow");
        if(!area(b)) return;
        each(b,[&](int x,int z) {
            auto [it,added]=sparse.try_emplace(key(x,z));
            if(added && width) {
                auto existing=dense(x,z);
                it->second.assign(existing.begin(),existing.end());
            }
            it->second.push_back(std::uint32_t(index));
        });
    }
    void clear_appended(std::size_t first) {
        if(width) { sparse.clear(); return; }
        for(auto it=sparse.begin();it!=sparse.end();) {
            auto& ids=it->second;
            while(!ids.empty() && ids.back()>=first) ids.pop_back();
            if(ids.empty()) it=sparse.erase(it);
            else ++it;
        }
    }
private:
    int x0=0,z0=0;
    std::uint32_t width=0,height=0;
    std::vector<std::uint32_t> offsets,values;
    std::unordered_map<std::int64_t,std::vector<std::uint32_t>> sparse;

    static std::uint64_t area(Bounds b) {
        if(b.left>b.right || b.top>b.bottom) return 0;
        const auto w=std::uint64_t(std::int64_t(b.right)-b.left+1);
        const auto h=std::uint64_t(std::int64_t(b.bottom)-b.top+1);
        if(w>std::numeric_limits<std::uint32_t>::max()/h) throw std::runtime_error("Spatial index overflow");
        return w*h;
    }
    template<class Fn> static void each(Bounds b,Fn fn) {
        if(b.top>b.bottom) return;
        for(std::int64_t x=b.left;x<=b.right;++x)
            for(std::int64_t z=b.top;z<=b.bottom;++z) fn(int(x),int(z));
    }
    std::uint32_t slot(int x,int z) const {
        return (std::uint32_t(x)-x0)*height+(std::uint32_t(z)-z0);
    }
    std::span<const std::uint32_t> dense(int x,int z) const {
        if(std::uint32_t(x)-x0>=width || std::uint32_t(z)-z0>=height) return {};
        const auto i=slot(x,z);
        return std::span(values).subspan(offsets[i],offsets[i+1]-offsets[i]);
    }
};

} // namespace forzero
