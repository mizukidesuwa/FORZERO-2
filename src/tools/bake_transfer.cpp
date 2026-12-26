#include "engine/transfer.hpp"
#include "render/baked_scene.hpp"
#include "render/transfer_cache.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>

using namespace forzero;
using Grid=RadianceGrid;
using Clock=std::chrono::steady_clock;
namespace fs=std::filesystem;

namespace {
using Bytes=std::vector<std::uint8_t>;
using Brick=std::array<std::uint8_t,Grid::kVolume>;
static_assert(Grid::kBrick==8 && Grid::kCell==4);
int coord(std::uint64_t key,int shift) {
    return int(std::int16_t(key>>shift))*8;
}

Bytes generate(const MeshPack& mesh,const Grid& grid) {
    const auto start=Clock::now();
    const auto keys=grid.page_keys();
    const auto& words=grid.words();
    if(keys.empty() || words.empty()) throw std::runtime_error("Missing source volume");
    std::unordered_map<std::uint64_t,Brick> volume;
    for(std::size_t p=0;p<keys.size();++p) {
        auto& brick=volume[keys[p]];
        for(int y=0;y<8;++y) {
            const auto offset=p*Grid::kHeader+y*3;
            auto cursor=words[offset];
            for(int i=0;i<64;++i) if(words[offset+1+i/32]&(1u<<(i%32))) {
                const auto code=words[cursor++]>>24;
                // Lamp markers emit but do not occlude. The leaves are
                // translucent. Opaque structural materials stop a ray.
                brick[y*64+i]=code==255?0:code==72?72:255;
            }
        }
    }
    auto density=[&](int x,int y,int z)->std::uint8_t {
        if(std::max({std::abs(x),std::abs(y),std::abs(z)})>=8*32768) return 0;
        const auto key=std::uint64_t(std::uint16_t(y>>3))<<32 |
                       std::uint64_t(std::uint16_t(z>>3))<<16 | std::uint16_t(x>>3);
        auto it=volume.find(key);
        return it==volume.end()?0:it->second[(y&7)*64+(z&7)*8+(x&7)];
    };

    std::vector<std::uint32_t> data(keys.size()*Grid::kHeader);
    double max_error=0,error=0;
    std::size_t samples=0;
    for(std::size_t p=0;p<keys.size();++p) {
        const auto key=keys[p];
        for(int layer=0;layer<8;++layer) {
            const auto offset=p*Grid::kHeader+layer*3;
            data[offset]=std::uint32_t(data.size());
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
                data[offset+1+i/32]|=1u<<(i%32);
                data.push_back(packed);
            }
        }
    }
    if(!samples || mesh.map_id.size()>32 || mesh.map_revision.size()>32)
        throw std::runtime_error("Invalid input for transfer cache");
    transfer_file::Header h{{'F','Z','T','R'},transfer_file::version,0,mesh.crc32,
                            {},{},std::uint32_t(keys.size()),std::uint32_t(data.size())};
    std::memcpy(h.id,mesh.map_id.data(),mesh.map_id.size());
    std::memcpy(h.revision,mesh.map_revision.data(),mesh.map_revision.size());
    Bytes bytes(sizeof h+8*keys.size()+4*data.size());
    std::memcpy(bytes.data(),&h,sizeof h);
    std::memcpy(bytes.data()+sizeof h,keys.data(),8*keys.size());
    std::memcpy(bytes.data()+sizeof h+8*keys.size(),data.data(),4*data.size());
    h.crc=crc32_bytes(bytes.data()+12,bytes.size()-12);
    std::memcpy(bytes.data(),&h,sizeof h);
    std::cout<<mesh.map_id<<" bricks="<<keys.size()<<" probes="<<samples
             <<" bytes="<<bytes.size()<<" mean_error="<<error/(4*samples)<<" max_error="<<max_error
             <<" crc="<<h.crc<<" build_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()<<'\n';
    return bytes;
}

// A camera snap translates the atlas by 64 m in X/Z and 16 m in Y.
// Compare every overlapping texel including negative coordinates, absent
// pages and empty cells. This isolates paging errors from the GPU relight.
void verify(const MeshPack& mesh,const Grid& grid,Bytes& bytes,TransferCache& cache) {
    auto require=[](bool ok){if(!ok) throw std::runtime_error("Transfer cache verification failed");};
    const auto keys=grid.page_keys();
    auto index=[](int x,int y,int z) {return 256*(64*(y/4)+z)+64*(y%4)+x;};
    std::vector<std::uint32_t> a(256*256),b(a);
    std::size_t occupied=0,checked=0,coarse_missing=0;
    double coarse_error=0;
    double extract_ms=0;
    for(int n=0;n<24;++n) {
        auto key=keys[keys.size()*n/24];
        int x=4*coord(key,0)-128,y=4*coord(key,32)-32,z=4*coord(key,16)-128;
        int dx=n%3==0?16:0,dy=n%3==1?4:0,dz=n%3==2?16:0;
        auto start=Clock::now();
        cache.extract(x,y,z,reinterpret_cast<std::uint8_t*>(a.data()));
        cache.extract(x+4*dx,y+4*dy,z+4*dz,reinterpret_cast<std::uint8_t*>(b.data()));
        extract_ms+=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        for(int j=dy;j<16;++j) for(int k=dz;k<64;++k) for(int i=dx;i<64;++i) {
            const auto v=a[index(i,j,k)];
            require(v==b[index(i-dx,j-dy,k-dz)]);
            occupied+=v!=0;
            // Compare nearest retained centre when decimating 4 m to
            // 8 m in all three axes. Count missing samples separately.
            if(v) {
                const auto coarse=a[index(i&~1,j&~1,k&~1)];
                if(!coarse) ++coarse_missing;
                else for(unsigned shift=0;shift<32;shift+=8)
                    coarse_error+=std::abs(int((v>>shift)&255)-int((coarse>>shift)&255))/254.;
            }
            ++checked;
        }
    }
    require(occupied>coarse_missing);
    std::cout<<mesh.map_id<<" overlap="<<checked<<" occupied="<<occupied
             <<" coarse_missing="<<coarse_missing<<" coarse_mae="<<coarse_error/(4*(occupied-coarse_missing))
             <<" extract_ms="<<extract_ms/48<<'\n';
    using Status=TransferCache::Status;
    cache.decode(bytes,mesh.map_id,mesh.map_revision,mesh.crc32^1);
    require(cache.status()==Status::Mismatch);
    cache.decode(bytes,mesh.map_id,mesh.map_revision+"!",mesh.crc32);
    require(cache.status()==Status::Mismatch);
    bytes[4]^=1;
    cache.decode(bytes,mesh.map_id,mesh.map_revision,mesh.crc32);
    require(cache.status()==Status::Unsupported);
    bytes[4]^=1;
    bytes.back()^=1;
    cache.decode(bytes,mesh.map_id,mesh.map_revision,mesh.crc32);
    require(cache.status()==Status::Invalid);
    cache.load("",mesh.map_revision,mesh.crc32);
    require(cache.status()==Status::Missing);
    cache.extract(0,0,0,reinterpret_cast<std::uint8_t*>(a.data()));
    require(std::ranges::all_of(a,[](auto v){return !v;}));
}

void bake(fs::path file,bool check) {
    if(file.extension()!=".fzmb") throw std::runtime_error("Expected an FZMB path");
    Grid grid;
    SignPack signs;
    baked::Pairing pairing{};
    double io=0,decode=0,grid_ms=0;
    const auto source=baked::load(file.string(),grid,signs,pairing,nullptr,io,decode,grid_ms);
    auto bytes=generate(source,grid);
    TransferCache cache;
    const auto decode_start=Clock::now();
    cache.decode(bytes,source.map_id,source.map_revision,source.crc32);
    const auto elapsed=std::chrono::duration<double,std::milli>(Clock::now()-decode_start).count();
    if(!cache.valid()) throw std::runtime_error("Invalid generated transfer");
    const auto dest=file.replace_extension(".fztr");
    if(check) {
        std::cout<<source.map_id<<" decode_ms="<<elapsed<<'\n';
        ReadOnlyFile stored;
        if(!stored.open(dest) || !std::ranges::equal(stored.bytes(),bytes))
            throw std::runtime_error("Transfer cache mismatch: "+dest.string());
        verify(source,grid,bytes,cache);
        return;
    }
    const auto tmp=dest.string()+"."+std::to_string(Clock::now().time_since_epoch().count())+".tmp";
    std::ofstream out(tmp,std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    out.close();
    if(!out) throw std::runtime_error("Cannot write transfer cache: "+tmp);
    fs::rename(tmp,dest);
}
} // namespace

int main(int argc,char** argv) try {
    const bool check=argc>1 && std::string_view(argv[1])=="--check";
    if(argc<=1+check) throw std::runtime_error("Usage: forzero_transfer [--check] scene.fzmb ...");
    for(int i=1+check;i<argc;++i) bake(argv[i],check);
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
