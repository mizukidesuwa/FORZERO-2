#pragma once

#include "engine/transfer.hpp"
#include "render/transfer_cache.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace forzero::transfer_file {

using Grid=RadianceGrid;
using Bytes=std::vector<std::uint8_t>;
using Brick=std::array<std::uint8_t,Grid::kVolume>;
static_assert(Grid::kBrick==8 && Grid::kCell==4 && Grid::kMasks==2);
inline int coord(std::uint64_t key,int shift) {
    return int(std::int16_t(key>>shift))*8;
}

// Official and local maps share the exact same sparse receivers, ray lengths,
// byte encoding and page order. Only the order of computing pages may vary.
class Solver {
public:
    struct Page {
        std::array<std::uint32_t,Grid::kHeader> header{};
        std::vector<std::uint32_t> probes;
    };

    Solver(std::vector<std::uint64_t> keys,std::span<const std::uint32_t> words)
        : keys_(std::move(keys)),pages_(keys_.size()) {
        if(keys_.empty() || words.empty()) throw std::runtime_error("Missing source volume");
        for(std::size_t p=0;p<keys_.size();++p) {
            auto& brick=volume_[keys_[p]];
            for(int y=0;y<8;++y) {
                const auto offset=p*Grid::kHeader+y*3;
                auto cursor=words[offset];
                for(int i=0;i<64;++i) if(words[offset+1+i/32]&(1u<<(i%32))) {
                    const auto code=words[cursor++]>>24;
                    brick[y*64+i]=code==255?0:code==72?72:255;
                }
            }
        }
    }

    const auto& keys() const {return keys_;}
    double max_error=0,error=0;
    std::size_t samples=0;

    // The furthest query from this brick reaches four cells, so it can
    // enter at most the directly adjacent bricks along any axis.
    bool reuse(std::size_t p,const Solver& old) {
        const auto key=keys_[p];
        const auto it=std::find(old.keys_.begin(),old.keys_.end(),key);
        if(it==old.keys_.end()) return false;
        const int x=coord(key,0),y=coord(key,32),z=coord(key,16);
        for(int dy=0;dy<=8;dy+=8) for(int dx=-8;dx<=8;dx+=8) for(int dz=-8;dz<=8;dz+=8) {
            if(dx && dz) continue;
            const auto* a=lookup(x+dx,y+dy,z+dz);
            const auto* b=old.lookup(x+dx,y+dy,z+dz);
            if(bool(a)!=bool(b) || (a && *a!=*b)) return false;
        }
        pages_[p]=old.pages_[it-old.keys_.begin()];
        samples+=pages_[p].probes.size();
        return true;
    }

    void solve(std::size_t p) {
        auto density=[this](int x,int y,int z)->std::uint8_t {
            const auto* brick=lookup(x,y,z);
            return brick?(*brick)[(y&7)*64+(z&7)*8+(x&7)]:0;
        };
        const auto key=keys_[p];
        auto& page=pages_[p];
        for(int layer=0;layer<8;++layer) {
            const auto offset=layer*3;
            page.header[offset]=std::uint32_t(page.probes.size());
            for(int i=0;i<64;++i) {
                int x=coord(key,0)+i%8,y=coord(key,32)+layer,z=coord(key,16)+i/8;
                if(!density(x,y,z) && !density(x,y+1,z) && !density(x+1,y,z) &&
                   !density(x-1,y,z) && !density(x,y,z+1) && !density(x,y,z-1)) continue;
                const auto v=transfer::visibility(x,y,z,density);
                std::uint32_t packed=0;
                for(int d=0;d<4;++d) {
                    const auto q=transfer::encode(v[d]);
                    packed|=std::uint32_t(q)<<(8*d);
                    const double e=std::abs(v[d]-(q-1)/254.);
                    max_error=std::max(e,max_error);
                    error+=e;
                }
                ++samples;
                page.header[offset+1+i/32]|=1u<<(i%32);
                page.probes.push_back(packed);
            }
        }
    }

    Bytes encode(const std::string& map,const std::string& revision,std::uint32_t crc) const {
        if(!samples || map.empty() || map.size()>32 || revision.empty() || revision.size()>32)
            throw std::runtime_error("Invalid input for transfer cache");
        std::vector<std::uint32_t> data(keys_.size()*Grid::kHeader);
        data.reserve(data.size()+samples);
        for(std::size_t p=0;p<keys_.size();++p) {
            const auto& page=pages_[p];
            auto dest=data.begin()+p*Grid::kHeader;
            std::copy(page.header.begin(),page.header.end(),dest);
            for(int y=0;y<8;++y) dest[3*y]+=std::uint32_t(data.size());
            data.insert(data.end(),page.probes.begin(),page.probes.end());
        }
        Header h{{'F','Z','T','R'},version,0,crc,{},{},std::uint32_t(keys_.size()),std::uint32_t(data.size())};
        std::memcpy(h.id,map.data(),map.size());
        std::memcpy(h.revision,revision.data(),revision.size());
        Bytes bytes(sizeof h+8*keys_.size()+4*data.size());
        std::memcpy(bytes.data(),&h,sizeof h);
        std::memcpy(bytes.data()+sizeof h,keys_.data(),8*keys_.size());
        std::memcpy(bytes.data()+sizeof h+8*keys_.size(),data.data(),4*data.size());
        h.crc=crc32_bytes(bytes.data()+12,bytes.size()-12);
        std::memcpy(bytes.data(),&h,sizeof h);
        return bytes;
    }

private:
    const Brick* lookup(int x,int y,int z) const {
        if(std::max({std::abs(x),std::abs(y),std::abs(z)})>=8*32768) return nullptr;
        const auto key=std::uint64_t(std::uint16_t(y>>3))<<32 |
                       std::uint64_t(std::uint16_t(z>>3))<<16 | std::uint16_t(x>>3);
        auto it=volume_.find(key);
        return it==volume_.end()?nullptr:&it->second;
    }
    std::vector<std::uint64_t> keys_;
    std::unordered_map<std::uint64_t,Brick> volume_;
    std::vector<Page> pages_;
};

} // namespace forzero::transfer_file
