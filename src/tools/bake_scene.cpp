#include "core/crc32.hpp"
#include "render/baked_scene.hpp"
#include "world/map_manager.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_map>

using namespace forzero;
namespace fs=std::filesystem;
namespace {
void require(bool ok,const std::string& label) {
    if(!ok) throw std::runtime_error("Bake mismatch: "+label);
}

struct Writer {
    std::ofstream out;
    std::uint32_t crc=0xffffffffu;
    Writer(const fs::path& path,const baked::Header& header):out(path,std::ios::binary) {
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.write(reinterpret_cast<const char*>(&header),sizeof(header));
        constexpr auto start=offsetof(baked::Header,source_crc);
        crc=crc32_update(crc,reinterpret_cast<const char*>(&header)+start,sizeof(header)-start);
    }
    void put(const void* data,std::size_t size) {
        if(!size) return;
        out.write(static_cast<const char*>(data),size);
        crc=crc32_update(crc,data,size);
    }
    template<class T> void array(const std::vector<T>& v) { put(v.data(),v.size()*sizeof(T)); }
    void finish() {
        crc^=0xffffffffu;
        out.seekp(offsetof(baked::Header,crc));
        out.write(reinterpret_cast<const char*>(&crc),4);
        out.close();
    }
};

void name(char (&field)[32],const std::string& value) {
    require(!value.empty() && value.size()<=32,"name");
    std::memcpy(field,value.data(),value.size());
}
void position(float (&field)[3],Vec3 p) {
    field[0]=float(p.x); field[1]=float(p.y); field[2]=float(p.z);
    require(field[0]==p.x && field[1]==p.y && field[2]==p.z,"precision of bounds or light");
}

// Hash the entire bit pattern. Positions on seams must stay identical, and
// signed zero, hard edges, paint boundaries and UV seeds must not be merged.
template<std::size_t N> using Bits=std::array<std::uint32_t,N>;
struct BitHash {
    template<std::size_t N> std::size_t operator()(const Bits<N>& words) const {
        std::uint64_t h=14695981039346656037ull;
        for(auto w:words) h=(h^w)*1099511628211ull;
        return std::size_t(h^(h>>32));
    }
};
struct Welded {
    std::vector<Bits<11>> vertices;
    std::vector<std::uint16_t> indices;
    std::vector<std::uint32_t> bases;
    std::uint32_t largest=0,pages=0;
};

bool weld(const SubmeshData& sm,Welded& result) {
    constexpr std::uint32_t limit=65535;
    // Group consecutive complete chunks into pages. Indices still have
    // their original order, including the separate appended LOD section.
    result.indices.resize(sm.index_count+(sm.index_count&1u));
    result.vertices.reserve(sm.vertex_count);
    std::unordered_map<Bits<11>,std::uint32_t,BitHash> local;
    std::uint32_t page=0;
    auto chunk=[&](const MeshChunk& ch) {
        local.clear();
        const auto first=std::uint32_t(result.vertices.size());
        auto range=[&](std::uint32_t index,std::uint32_t count) {
            for(std::size_t i=index;i<std::size_t(index)+count;++i) {
                Bits<11> key;
                std::memcpy(key.data(),sm.vertices.data()+std::size_t(sm.indices[i])*11,44);
                auto [it,inserted]=local.try_emplace(key,std::uint32_t(local.size()));
                if(inserted) result.vertices.push_back(key);
                if(local.size()>limit) return false;
                result.indices[i]=std::uint16_t(it->second);
            }
            return true;
        };
        if(!range(ch.first_index,ch.index_count) || !range(ch.far_first_index,ch.far_index_count)) return false;
        result.largest=std::max(result.largest,std::uint32_t(local.size()));
        if(result.vertices.size()-page>limit) page=first;
        if(result.bases.empty() || page!=result.bases.back()) ++result.pages;
        result.bases.push_back(page);
        auto rebase=[&](std::uint32_t index,std::uint32_t count) {
            for(std::size_t i=index;i<std::size_t(index)+count;++i)
                result.indices[i]=std::uint16_t(result.indices[i]+first-page);
        };
        rebase(ch.first_index,ch.index_count);
        rebase(ch.far_first_index,ch.far_index_count);
        return true;
    };
    if(sm.chunks.empty()) return chunk({0,sm.index_count});
    for(const auto& ch:sm.chunks) if(!chunk(ch)) return false;
    return true;
}

// Repeated UVs and shading attributes have different seams. Store their bit
// patterns independently. Positions stay binary32 at the original scale.
struct Dictionary {
    std::vector<Bits<4>> vertices;
    std::vector<Bits<2>> uvs;
    std::vector<Bits<6>> surfaces;
    std::uint32_t uv_count=0;

    bool encode(const std::vector<Bits<11>>& input) {
        std::unordered_map<Bits<2>,std::uint32_t,BitHash> uv_ids;
        std::unordered_map<Bits<6>,std::uint32_t,BitHash> ids;
        vertices.reserve(input.size());
        for(const auto& v:input) {
            const Bits<2> uv{v[9],v[10]};
            auto [u,new_uv]=uv_ids.try_emplace(uv,std::uint32_t(uvs.size()));
            if(new_uv) uvs.push_back(uv);
            Bits<6> key;
            std::copy_n(v.begin()+3,6,key.begin());
            auto [it,inserted]=ids.try_emplace(key,std::uint32_t(surfaces.size()));
            if(inserted) surfaces.push_back(key);
            if(uvs.size()>FZ_MAP_UVS || surfaces.size()+(uvs.size()+2)/3>UINT32_MAX/FZ_MAP_UVS) return false;
            vertices.push_back({v[0],v[1],v[2],it->second*FZ_MAP_UVS+u->second});
        }
        uv_count=std::uint32_t(uvs.size());
        const auto prefix=(uv_count+2)/3;
        uvs.resize(prefix*3);
        for(auto& vertex:vertices) vertex[3]+=prefix*FZ_MAP_UVS;
        return vertices.size()*16+(surfaces.size()+prefix)*24<input.size()*44;
    }
};

void check_encoding_limits() {
    // The shipped maps need multiple pages, but none currently exhaust
    // a single chunk's 16-bit address space. Cover both overflow paths.
    SubmeshData sm;
    sm.vertex_count=sm.index_count=65538;
    sm.vertices.resize(std::size_t(sm.vertex_count)*11);
    for(std::uint32_t i=0;i<sm.vertex_count;++i) {
        sm.indices.push_back(i);
        sm.vertices[i*11]=float(i);
        sm.vertices[i*11+9]=float(i);
    }
    Welded large;
    require(!weld(sm,large),"oversized chunk must keep 32-bit indices");
    sm.chunks={{0,65535,65538,3},{65535,3,65541,3}};
    sm.indices.insert(sm.indices.end(),{65534,1,0,65537,65536,65535});
    sm.index_count=std::uint32_t(sm.indices.size());
    Welded paged;
    require(weld(sm,paged) && paged.bases==std::vector<std::uint32_t>{0,65535} &&
            paged.vertices.size()==sm.vertex_count,"16-bit page boundary");
    for(std::size_t i=0;i<sm.indices.size();++i) {
        const auto base=paged.bases[sm.indices[i]>=65535];
        require(base+paged.indices[i]==sm.indices[i],"page-relative near/far indices");
    }
    Dictionary dict;
    require(!dict.encode(paged.vertices),"UV dictionary overflow must retain full attributes");
}

void part(Writer& output,const SubmeshData& sm) {
    baked::Part p{};
    name(p.name,sm.name);
    p.material=sm.material_id;
    p.flags=sm.flags;
    p.vertices=sm.vertex_count;
    p.indices=sm.index_count;
    p.chunks=std::uint32_t(sm.chunks.size());
    p.index_bytes=4;
    Welded welded;
    Dictionary dict;
    if(!baked::needs_cpu(sm.name,sm.material_id) && weld(sm,welded)) {
        p.index_bytes=2;
        p.vertices=std::uint32_t(welded.vertices.size());
        if(dict.encode(welded.vertices)) {
            p.attributes=std::uint32_t(dict.surfaces.size()+dict.uvs.size()/3);
            p.uvs=dict.uv_count;
        }
        std::cout<<"  "<<sm.name<<" vertices="<<sm.vertex_count<<" -> "<<p.vertices
                 <<" max_chunk="<<welded.largest<<" pages="<<welded.pages<<" attributes="<<p.attributes<<'\n';
    }
    Vec3 lo,hi;
    compute_mesh_aabb(sm.vertices,lo,hi,11);
    position(p.lo,lo); position(p.hi,hi);
    output.put(&p,sizeof(p));
    for(std::size_t i=0;i<sm.chunks.size();++i) {
        const auto& ch=sm.chunks[i];
        baked::Chunk c{};
        c.first=ch.first_index;
        c.count=ch.index_count;
        c.far_first=ch.far_first_index;
        c.far_count=ch.far_index_count;
        c.base=p.index_bytes==2?welded.bases[i]:0;
        position(c.lo,ch.aabb_min); position(c.hi,ch.aabb_max);
        output.put(&c,sizeof(c));
    }
    if(p.index_bytes==2) {
        if(p.attributes) {
            output.array(dict.vertices);
            output.array(dict.uvs);
            output.array(dict.surfaces);
        } else output.array(welded.vertices);
        output.array(welded.indices);
    } else {
        output.array(sm.vertices);
        output.array(sm.indices);
    }
}

// Store each scanline independently so upload pages can split a layer.
std::vector<std::uint8_t> sign_runs(const SignGroupData& g,const std::vector<std::uint32_t>& layers) {
    const unsigned bpp=g.is_mask?1:4;
    std::vector<std::uint8_t> bytes;
    const auto row_bytes=std::size_t(g.width)*bpp;
    for(auto layer:layers) for(std::size_t y=0;y<g.height;++y) {
        const auto* row=g.pixels.data()+(std::size_t(layer)*g.height+y)*row_bytes;
        auto emit=[&](std::size_t x,std::size_t n,bool run) {
            while(n) {
                const auto count=std::min<std::size_t>(n,32767);
                const auto code=std::uint16_t(count|(run?0x8000:0));
                bytes.push_back(std::uint8_t(code));
                bytes.push_back(std::uint8_t(code>>8));
                bytes.insert(bytes.end(),row+x*bpp,row+(x+(run?1:count))*bpp);
                x+=count;
                n-=count;
            }
        };
        std::size_t start=0;
        for(std::size_t x=0;x<g.width;) {
            auto end=x+1;
            while(end<g.width && !std::memcmp(row+x*bpp,row+end*bpp,bpp)) ++end;
            if((end-x-1)*bpp>4) {
                emit(start,x-start,false);
                emit(x,end-x,true);
                start=end;
            }
            x=end;
        }
        emit(start,g.width-start,false);
    }
    return bytes;
}

void write_signs(Writer& output,const SignPack& pack) {
    const auto n=std::uint32_t(pack.groups.size());
    output.put(&n,sizeof(n));
    for(const auto& g:pack.groups) {
        // Only label.w is a texture-array index. The paper colour and
        // geometry stay per face even when they reference the same mask.
        const auto stride=std::size_t(g.width)*g.height*(g.is_mask?1:4);
        std::unordered_map<std::string_view,std::uint32_t> ids;
        std::vector<std::uint32_t> layers,remap;
        for(std::uint32_t layer=0;layer<g.layer_count;++layer) {
            const auto* p=reinterpret_cast<const char*>(g.pixels.data()+layer*stride);
            const auto [it,added]=ids.emplace(std::string_view(p,stride),std::uint32_t(layers.size()));
            if(added) layers.push_back(layer);
            remap.push_back(it->second);
        }
        auto vertices=g.vertices;
        for(std::size_t i=14;i<vertices.size();i+=15) {
            auto& id=vertices[i];
            require(id>=0 && id<float(g.layer_count) && id==std::floor(id),"sign layer");
            id=float(remap[std::size_t(id)]);
        }
        const auto encoded=sign_runs(g,layers);
        const auto len=encoded.size()<stride*layers.size()?std::uint32_t(encoded.size()):0u;
        baked::Sign header{g.width,g.height,std::uint32_t(layers.size()),g.is_mask?1u:4u,
                           std::uint32_t(vertices.size()/15),std::uint32_t(g.indices.size()),len};
        output.put(&header,sizeof(header));
        if(len) output.array(encoded);
        else for(auto layer:layers) output.put(g.pixels.data()+layer*stride,stride);
        output.array(vertices);
        output.array(g.indices);
    }
}

void compare_signs(const SignPack& a,const SignPack& b) {
    require(a.groups.size()==b.groups.size(),"sign group count");
    for(std::size_t i=0;i<a.groups.size();++i) {
        const auto& src=a.groups[i];
        const auto& dst=b.groups[i];
        require(src.width==dst.width && src.height==dst.height && src.layer_count>=dst.layer_count &&
                src.is_mask==dst.is_mask && src.vertices.size()==dst.vertices.size() &&
                src.indices==dst.indices,"sign groups");
        std::vector<int> target(src.layer_count,-1);
        for(std::size_t at=0;at<src.vertices.size();at+=15) {
            require(!std::memcmp(src.vertices.data()+at,dst.vertices.data()+at,14*sizeof(float)),"sign face");
            const float id=src.vertices[at+14];
            require(id>=0 && id<float(src.layer_count) && id==std::floor(id),"source layer");
            auto& index=target[std::size_t(id)];
            const int encoded=int(dst.vertices[at+14]);
            require(index<0 || index==encoded,"inconsistent layer mapping");
            index=encoded;
        }
        const auto size=std::size_t(src.width)*src.height*(src.is_mask?1:4);
        std::vector<std::uint8_t> pixels(size);
        for(std::size_t j=0;j<src.layer_count;++j) {
            require(target[j]>=0,"unreferenced source layer");
            dst.copy_rows(pixels.data(),std::uint32_t(target[j])*src.height,src.height);
            require(!std::memcmp(pixels.data(),src.pixels.data()+j*size,size),"sign pixels");
        }
    }
}

void write_file(const LoadedMapBundle& source,const fs::path& path) {
    const auto& m=source.mesh;
    const auto keys=source.light.page_keys();
    baked::Header h{};
    std::memcpy(h.magic,"FZMB",4);
    h.format=baked::version;
    h.source_crc=m.crc32;
    h.world_crc=source.world->crc32();
    h.props_crc=source.props.crc32;
    h.signs_crc=source.signs.crc32;
    name(h.id,m.map_id);
    name(h.revision,m.map_revision);
    std::copy_n(m.bounds,4,h.bounds);
    std::copy_n(m.rear,3,h.rear);
    std::copy_n(m.front,3,h.front);
    std::copy_n(m.pivot,3,h.pivot);
    h.tyre_radius=m.tyre_radius;
    h.cover_x=m.cover_origin_x;
    h.cover_z=m.cover_origin_z;
    h.cover_size=m.cover_size;
    h.lamps=std::uint32_t(m.lamp_sites.size());
    h.keys=std::uint32_t(keys.size());
    h.words=std::uint32_t(source.light.words().size());
    h.meshes=std::uint32_t(m.submeshes.size());
    Writer output(path,h);
    output.array(m.cover_pixels);
    for(auto p:m.lamp_sites) {
        float xyz[3];
        position(xyz,p);
        output.put(xyz,sizeof(xyz));
    }
    output.array(keys);
    output.array(source.light.words());
    for(const auto& sm:m.submeshes) part(output,sm);
    write_signs(output,source.signs);
    output.finish();
}

bool same(Vec3 a,Vec3 b) { return a.x==b.x && a.y==b.y && a.z==b.z; }

void compare_part(const SubmeshData& src,const SubmeshData& dst) {
    require(src.name==dst.name && src.material_id==dst.material_id && src.flags==dst.flags &&
            src.index_count==dst.index_count && src.chunks.size()==dst.chunks.size(),src.name+" metadata");
    Vec3 lo,hi;
    compute_mesh_aabb(src.vertices,lo,hi,11);
    require(same(lo,dst.view.lo) && same(hi,dst.view.hi),src.name+" mesh bounds");
    if(baked::needs_cpu(src.name,src.material_id)) {
        require(src.vertex_count==dst.vertex_count && src.indices==dst.indices &&
                !std::memcmp(src.vertices.data(),dst.vertices.data(),src.vertices.size()*sizeof(float)),src.name+" CPU");
        return;
    }
    const auto& v=dst.view;
    // Check every triangle corner (including appended LOD), not just the
    // number of unique positions. This also detects normal, UV and seed loss.
    auto check=[&](std::size_t first,std::uint32_t count,std::uint32_t base) {
        for(std::size_t i=first;i<first+count;++i) {
            std::uint32_t idx=0;
            const std::size_t width=v.short_indices?2:4;
            std::memcpy(&idx,v.indices.data()+width*i,width);
            const auto* original=src.vertices.data()+std::size_t(src.indices.at(i))*11;
            const auto* stored=v.vertices.data()+std::size_t(idx+base)*(v.attributes.empty()?44:16);
            const auto* tail=stored+12;
            const auto* uv=v.attributes.empty()?tail+24:nullptr;
            if(!v.attributes.empty()) {
                std::uint32_t id;
                std::memcpy(&id,tail,4);
                tail=v.attributes.data()+std::size_t(id/FZ_MAP_UVS)*24;
                uv=v.attributes.data()+std::size_t(id%FZ_MAP_UVS)*8;
            }
            if(std::memcmp(original,stored,12) || std::memcmp(original+3,tail,24) || std::memcmp(original+9,uv,8))
                throw std::runtime_error(src.name+" first differing corner "+std::to_string(i));
        }
    };
    if(src.chunks.empty()) check(0,src.index_count,0);
    for(std::size_t i=0;i<src.chunks.size();++i) {
        const auto& a=src.chunks[i];
        const auto& b=dst.chunks[i];
        require(a.first_index==b.first_index && a.index_count==b.index_count &&
                a.far_first_index==b.far_first_index && a.far_index_count==b.far_index_count &&
                same(a.aabb_min,b.aabb_min) && same(a.aabb_max,b.aabb_max),src.name+" chunks/LOD");
        check(a.first_index,a.index_count,b.base_vertex);
        check(a.far_first_index,a.far_index_count,b.base_vertex);
    }
}

void verify(const LoadedMapBundle& source,const fs::path& path) {
    const auto& a=source.mesh;
    RadianceGrid light;
    baked::Pairing pairing;
    double io=0,decode=0,grid=0;
    SignPack signs;
    const auto b=baked::load(path.string(),light,signs,pairing,nullptr,io,decode,grid);
    compare_signs(source.signs,signs);
    require(b.map_id==a.map_id && b.map_revision==a.map_revision && b.crc32==a.crc32 &&
            pairing.world==source.world->crc32() && pairing.props==source.props.crc32 &&
            pairing.signs==source.signs.crc32,"asset pairing");
    require(!std::memcmp(a.bounds,b.bounds,sizeof(a.bounds)) && !std::memcmp(a.front,b.front,sizeof(a.front)) &&
            !std::memcmp(a.rear,b.rear,sizeof(a.rear)) && !std::memcmp(a.pivot,b.pivot,sizeof(a.pivot)) &&
            a.tyre_radius==b.tyre_radius && a.cover_size==b.cover_size && a.cover_origin_x==b.cover_origin_x &&
            a.cover_origin_z==b.cover_origin_z && a.cover_pixels==b.cover_pixels,"anchors and ground cover");
    require(a.lamp_sites.size()==b.lamp_sites.size() &&
            std::equal(a.lamp_sites.begin(),a.lamp_sites.end(),b.lamp_sites.begin(),same),"lamps");
    require(source.light.page_keys()==light.page_keys() && source.light.words()==light.words() &&
            source.light.valid()==light.valid(),"grid pages and occupancy");
    std::vector<std::uint8_t> old_atlas(RadianceGrid::kAtlasEdge*RadianceGrid::kAtlasEdge*4);
    auto atlas=old_atlas;
    for (int i=0;i<32;++i) {
        const int x=int(std::floor((a.bounds[0]+(a.bounds[1]-a.bounds[0])*(i/31.0))/32))*32-128;
        const int z=int(std::floor((a.bounds[2]+(a.bounds[3]-a.bounds[2])*((i*11%32)/31.0))/32))*32-128;
        const int y=(i%9-4)*4;
        source.light.extract(x,y,z,old_atlas.data());
        light.extract(x,y,z,atlas.data());
        require(old_atlas==atlas,"light extraction "+std::to_string(i));
    }
    std::size_t corners=0,vertices=0,bytes=0,chunks=0;
    require(a.submeshes.size()==b.submeshes.size(),"mesh count");
    for (std::size_t i=0;i<a.submeshes.size();++i) {
        const auto& dst=b.submeshes[i];
        compare_part(a.submeshes[i],dst);
        if(dst.name.starts_with("bike_")) continue;
        corners+=dst.index_count;
        vertices+=dst.vertex_count;
        chunks+=dst.chunks.size();
        bytes+=dst.view.vertices.size()+dst.view.attributes.size()+dst.view.indices.size()+4*(dst.vertices.size()+dst.indices.size());
    }
    std::cout<<"[BAKE] "<<a.map_id<<" source="<<a.file_bytes<<" file="<<b.file_bytes
             <<" geometry="<<bytes<<" vertices="<<vertices<<" corners="<<corners<<" chunks="<<chunks
             <<" light_words="<<light.words().size()<<" grid_ms="<<grid<<" decode_ms="<<decode<<" verified\n";
}

void bake(MapDescriptor desc,bool check) {
    auto file=fs::path(desc.mesh_path);
    const fs::path target=file.replace_extension(".fzmb");
    desc.mesh_path=file.replace_extension(".fzmesh").generic_string();
    auto source=load_map_bundle(desc,{});
    require(source->mesh.version==4 && !source->mesh.baked,"expected FZMS v4");
    if(source->light.valid() && source->light.words().empty())
        source->light=RadianceGrid::prepare(source->mesh,nullptr,true);
    if(check) return verify(*source,target);
    const auto tmp=target.string()+"."+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".tmp";
    try {
        write_file(*source,tmp);
        verify(*source,tmp);
        fs::rename(tmp,target);
    } catch(...) {
        std::error_code ec;
        fs::remove(tmp,ec);
        throw;
    }
}
} // namespace

int main(int argc,char** argv) try {
    bool check=false;
    std::string id="all";
    for(int i=1;i<argc;++i) {
        const std::string option=argv[i];
        if(option=="--check") check=true;
        else if(option.starts_with("--map=")) id=option.substr(6);
        else throw std::runtime_error("Usage: forzero_bake [--map=all|id] [--check]");
    }
    const auto catalog=build_map_catalog();
    if (id!="all" && !find_map_desc(catalog,id)) throw std::runtime_error("Unknown map: "+id);
    if(check) check_encoding_limits();
    for(const auto& m:catalog) if(id=="all" || id==m.id) bake(m,check);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"[BAKE] "<<e.what()<<'\n';
    return 1;
}
