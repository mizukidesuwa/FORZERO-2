#include "render/baked_scene.hpp"
#include "core/crc32.hpp"
#include "core/read_only_file.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace forzero::baked {
namespace {
using Clock=std::chrono::steady_clock;
using Bytes=std::span<const std::uint8_t>;

void require(bool valid,const char* reason) {
    if(!valid) throw std::runtime_error(std::string("Invalid FZMB ")+reason);
}

void checkpoint(const std::atomic_bool* cancel) {
    if(cancel && cancel->load(std::memory_order_relaxed)) throw std::runtime_error("Map load cancelled");
}

struct Reader {
    Bytes data;
    Bytes take(std::size_t count,std::size_t width=1) {
        require(count<=data.size()/width,"section length");
        const auto bytes=data.first(count*width);
        data=data.subspan(bytes.size());
        return bytes;
    }
    template<class T> T scalar() {
        T value;
        std::memcpy(&value,take(sizeof(T)).data(),sizeof(T));
        return value;
    }
    template<class T> std::vector<T> array(std::size_t count) {
        const auto bytes=take(count,sizeof(T));
        std::vector<T> values(count);
        if(count) std::memcpy(values.data(),bytes.data(),bytes.size());
        return values;
    }
};

std::string name(const char (&text)[32]) {
    auto end=std::find(text,text+32,'\0');
    require(end!=text,"empty name");
    return {text,end};
}
Vec3 point(const float* p) {
    require(std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]),"non-finite point");
    return {p[0],p[1],p[2]};
}
void bounds(Vec3& lo,Vec3& hi,const float* a,const float* b) {
    lo=point(a);
    hi=point(b);
    require(lo.x<=hi.x && lo.y<=hi.y && lo.z<=hi.z,"bounds");
}

template<class T>
void check_indices(const SubmeshData& sm,Bytes bytes,const std::atomic_bool* cancel) {
    std::uint32_t next=0;
    auto range=[&](std::uint32_t first,std::uint32_t count,std::uint32_t limit) {
        require(first==next && count && !(count%3) && count<=sm.index_count-next &&
                limit && (sizeof(T)==4 || limit<=UINT16_MAX),"draw range");
        next+=count;
        for(auto i=first;i<next;++i) {
            T index;
            std::memcpy(&index,bytes.data()+std::size_t(i)*sizeof(T),sizeof(T));
            if(index>=limit) throw std::runtime_error("Invalid FZMB vertex index: "+sm.name);
        }
    };
    if(sm.chunks.empty()) range(0,sm.index_count,sm.vertex_count);
    else require(!sm.chunks.front().base_vertex,"draw range");
    // Near and far ranges are stored separately, but both must stay
    // inside the same page. A 32-bit fallback never has a base offset.
    for(bool far:{false,true}) for(std::size_t i=0;i<sm.chunks.size();) {
        checkpoint(cancel);
        const auto base=sm.chunks[i].base_vertex;
        auto end=i+1;
        while(end<sm.chunks.size() && sm.chunks[end].base_vertex==base) ++end;
        const auto stop=end==sm.chunks.size()?sm.vertex_count:sm.chunks[end].base_vertex;
        require(stop>base && stop<=sm.vertex_count && (sizeof(T)==2 || !base),"draw range");
        for(;i<end;++i) {
            const auto& ch=sm.chunks[i];
            if(!far) range(ch.first_index,ch.index_count,stop-base);
            else if(ch.far_index_count) range(ch.far_first_index,ch.far_index_count,stop-base);
        }
    }
    require(next==sm.index_count,"incomplete index ranges");
}
} // namespace

MeshPack load(const std::string& path,RadianceGrid& light,SignPack& signs,Pairing& pairing,
              const std::atomic_bool* cancel,double& read_ms,double& decode_ms,double& grid_ms) {
    checkpoint(cancel);
    const auto t0=Clock::now();
    auto file=std::make_shared<ReadOnlyFile>();
    if(!file->open(path)) throw std::runtime_error("Cannot open FZMB: "+path);
    Reader r{file->bytes()};
    const auto h=r.scalar<Header>();
    require(!std::memcmp(h.magic,"FZMB",4) && h.format==version,"magic or version");
    const auto mapped=Clock::now();
    read_ms=std::chrono::duration<double,std::milli>(mapped-t0).count();
    std::uint32_t crc=0xffffffffu;
    auto payload=file->bytes().subspan(offsetof(Header,source_crc));
    while(!payload.empty()) {
        checkpoint(cancel);
        const auto n=std::min<std::size_t>(payload.size(),512*1024);
        crc=crc32_update(crc,payload.data(),n);
        payload=payload.subspan(n);
    }
    if((crc^0xffffffffu)!=h.crc) throw std::runtime_error("FZMB CRC32 mismatch: "+path);
    MeshPack pack;
    pack.check_ms=std::chrono::duration<double,std::milli>(Clock::now()-mapped).count();
    pack.baked=true;
    pack.version=4;
    pack.crc32=h.source_crc;
    pack.file_bytes=file->size();
    pack.map_id=name(h.id);
    pack.map_revision=name(h.revision);
    pairing={h.world_crc,h.props_crc,h.signs_crc};
    for(float v:h.bounds) require(std::isfinite(v),"map bounds");
    require(h.bounds[0]<=h.bounds[1] && h.bounds[2]<=h.bounds[3],"map bounds");
    point(h.rear); point(h.front); point(h.pivot);
    require(std::isfinite(h.tyre_radius) && h.tyre_radius>0,"tyre radius");
    require(std::isfinite(h.cover_x) && std::isfinite(h.cover_z),"cover origin");
    std::copy_n(h.bounds,4,pack.bounds);
    std::copy_n(h.rear,3,pack.rear);
    std::copy_n(h.front,3,pack.front);
    std::copy_n(h.pivot,3,pack.pivot);
    pack.tyre_radius=h.tyre_radius;
    pack.cover_origin_x=h.cover_x;
    pack.cover_origin_z=h.cover_z;
    pack.cover_size=h.cover_size;
    require(!h.cover_size || h.cover_size<=r.data.size()/h.cover_size,"cover size");
    pack.cover_pixels=r.array<std::uint8_t>(std::size_t(h.cover_size)*h.cover_size);
    require(h.lamps<=r.data.size()/12,"lamp count");
    pack.lamp_sites.reserve(h.lamps);
    for(std::uint32_t i=0;i<h.lamps;++i) {
        const float xyz[]{r.scalar<float>(),r.scalar<float>(),r.scalar<float>()};
        pack.lamp_sites.push_back(point(xyz));
    }

    const auto grid_start=Clock::now();
    require(h.keys<=RadianceGrid::kMaxBricks && h.words<=h.keys*(RadianceGrid::kHeader+RadianceGrid::kVolume),"grid size");
    auto keys=r.array<std::uint64_t>(h.keys);
    light=RadianceGrid::from_packed(keys,r.array<std::uint32_t>(h.words));
    grid_ms=std::chrono::duration<double,std::milli>(Clock::now()-grid_start).count();

    require(h.meshes && h.meshes<=r.data.size()/sizeof(Part),"mesh count");
    pack.submeshes.reserve(h.meshes);
    for(std::uint32_t i=0;i<h.meshes;++i) {
        checkpoint(cancel);
        const auto part=r.scalar<Part>();
        auto& sm=pack.submeshes.emplace_back();
        sm.name=name(part.name);
        sm.flags=part.flags;
        sm.material_id=part.material;
        sm.vertex_count=part.vertices;
        sm.index_count=part.indices;
        const bool cpu=needs_cpu(sm.name,part.material);
        require(part.vertices && part.vertices<=UINT32_MAX/44 && part.indices && part.indices<=UINT32_MAX/4 &&
                (part.index_bytes==4 || (!cpu && part.index_bytes==2)),"buffer size or layout");
        require(part.chunks<=part.indices/3 && part.chunks<=r.data.size()/sizeof(Chunk),"chunk count");
        bounds(sm.view.lo,sm.view.hi,part.lo,part.hi);
        sm.chunks.reserve(part.chunks);
        for(std::uint32_t j=0;j<part.chunks;++j) {
            const auto ch=r.scalar<Chunk>();
            auto& dst=sm.chunks.emplace_back();
            dst.first_index=ch.first;
            dst.index_count=ch.count;
            dst.far_first_index=ch.far_first;
            dst.far_index_count=ch.far_count;
            dst.base_vertex=ch.base;
            bounds(dst.aabb_min,dst.aabb_max,ch.lo,ch.hi);
        }
        const auto prefix=(part.uvs+2)/3;
        require((!part.attributes && !part.uvs) || (!cpu && part.uvs && part.uvs<=FZ_MAP_UVS &&
                part.attributes>prefix && part.attributes<=UINT32_MAX/FZ_MAP_UVS &&
                part.attributes-prefix<=part.vertices),
                "attribute table");
        const auto vertices=r.take(part.vertices,part.attributes?16:44);
        const auto attributes=r.take(part.attributes,24);
        if(part.attributes) {
            for (std::size_t pos=12;pos<vertices.size();pos+=16) {
                std::uint32_t id;
                std::memcpy(&id,vertices.data()+pos,4);
                if(id/FZ_MAP_UVS<prefix || id/FZ_MAP_UVS>=part.attributes || id%FZ_MAP_UVS>=part.uvs)
                    throw std::runtime_error("Invalid FZMB attribute index: "+sm.name);
            }
        }
        const auto padded=(std::size_t(part.indices)*part.index_bytes+3)&~std::size_t(3);
        const auto indices=r.take(padded);
        if(part.index_bytes==2) check_indices<std::uint16_t>(sm,indices,cancel);
        else check_indices<std::uint32_t>(sm,indices,cancel);
        if(cpu) {
            sm.vertices.resize(std::size_t(part.vertices)*11);
            sm.indices.resize(part.indices);
            std::memcpy(sm.vertices.data(),vertices.data(),vertices.size());
            std::memcpy(sm.indices.data(),indices.data(),indices.size());
        } else {
            sm.view.owner=file;
            sm.view.vertices=vertices;
            sm.view.indices=indices;
            sm.view.attributes=attributes;
            sm.view.short_indices=part.index_bytes==2;
        }
    }
    signs.crc32=h.signs_crc;
    const auto groups=r.scalar<std::uint32_t>();
    require(groups<=r.data.size()/sizeof(Sign),"sign group count");
    signs.groups.reserve(groups);
    for(std::uint32_t i=0;i<groups;++i) {
        checkpoint(cancel);
        const auto s=r.scalar<Sign>();
        require((s.bpp==1 || s.bpp==4) && s.width && s.height && s.layers &&
                s.width<=UINT32_MAX/s.height/s.layers/s.bpp,"sign dimensions");
        require(s.vertices && s.vertices%4==0 && s.vertices<=UINT32_MAX/60 &&
                s.indices==s.vertices/4*6,"sign geometry");
        auto& g=signs.groups.emplace_back();
        g.width=s.width;
        g.height=s.height;
        g.layer_count=s.layers;
        g.is_mask=s.bpp==1;
        g.source=file;
        g.pixels=r.take(s.encoded?s.encoded:s.width*s.height*s.layers*s.bpp);
        if(s.encoded) g.index_runs();
        g.vertices=r.array<float>(std::size_t(s.vertices)*15);
        g.indices=r.array<std::uint32_t>(s.indices);
        for(auto index:g.indices) require(index<s.vertices,"sign vertex index");
        for(std::size_t v=14;v<g.vertices.size();v+=15) {
            const float layer=g.vertices[v];
            require(layer>=0 && layer<float(s.layers) && layer==std::floor(layer),"sign texture layer");
        }
    }
    require(r.data.empty(),"trailing bytes");
    decode_ms=std::chrono::duration<double,std::milli>(Clock::now()-mapped).count();
    return pack;
}
} // namespace forzero::baked
