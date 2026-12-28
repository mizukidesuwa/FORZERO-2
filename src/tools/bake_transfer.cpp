#include "render/transfer_bake.hpp"
#include "world/map_manager.hpp"
#include "world/map_library.hpp"
#include "world/map_limits.hpp"
#include "render/baked_scene.hpp"
#include "render/transfer_cache.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>

using namespace forzero;
using Grid=RadianceGrid;
using Clock=std::chrono::steady_clock;
namespace fs=std::filesystem;

namespace {
using Bytes=std::vector<std::uint8_t>;
using transfer_file::coord;

Bytes generate(const MeshPack& mesh,const Grid& grid) {
    const auto start=Clock::now();
    transfer_file::Solver solver(grid.page_keys(),grid.words());
    for(std::size_t p=0;p<solver.keys().size();++p) solver.solve(p);
    auto bytes=solver.encode(mesh.map_id,mesh.map_revision,mesh.crc32);
    transfer_file::Header h{};
    std::memcpy(&h,bytes.data(),sizeof(h));
    std::cout<<mesh.map_id<<" bricks="<<solver.keys().size()<<" probes="<<solver.samples
             <<" bytes="<<bytes.size()<<" mean_error="<<solver.error/(4*solver.samples)<<" max_error="<<solver.max_error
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

void verify_queue() {
    using Status=TransferCache::Status;
    auto require=[](bool ok) {if(!ok) throw std::runtime_error("Progressive transfer verification failed");};
    const std::vector<std::uint64_t> keys{0,1,4};
    auto source=[&](std::uint32_t code) {
        std::vector<std::uint32_t> words(keys.size()*Grid::kHeader);
        for(std::size_t p=0;p<keys.size();++p) {
            for(int y=0;y<8;++y) {
                auto offset=p*Grid::kHeader+3*y;
                words[offset]=std::uint32_t(words.size());
                if(y) continue;
                words[offset+1]=p==0?128:1;
                words.push_back(p==1?code:0x80000000u);
            }
        }
        auto g=Grid::from_packed(keys,std::move(words));
        g.preview_transfer="assets/maps/.transfer-fixture-missing/scene.fztr";
        return g;
    };
    auto grid=source(0x80000000u),edited=source(0x48000000u);
    transfer_file::Solver old(keys,grid.words()),updated(keys,edited.words()),full(keys,edited.words());
    for(auto p:{0,1,2}) old.solve(p);
    require(!updated.reuse(0,old) && !updated.reuse(1,old) && updated.reuse(2,old));
    updated.solve(1);
    updated.solve(0);
    for(auto p:{2,0,1}) full.solve(p);
    require(updated.encode("test","edited",2)==full.encode("test","edited",2));
    require(updated.encode("test","edited",2)!=old.encode("test","edited",2));
    const auto scratch=fs::path("build/scratch")/("transfer-"+std::to_string(Clock::now().time_since_epoch().count()));
    fs::create_directories(scratch.parent_path());
    require(fs::create_directory(scratch));
    const auto storage=scratch/".transfer-light";
    grid.preview_transfer=edited.preview_transfer=scratch/"scene.fztr";
    TransferQueue queue;
    queue.set_storage(scratch);
    TransferCache cache;
    queue.load(cache,"test","v1",1,grid);
    require(cache.status()==Status::Missing && queue.pending());
    for(int i=0;i<64;++i) queue.advance({},0,15);
    require(queue.pending() && !queue.prepared());
    queue.trim();
    require(!queue.pending() && !queue.prepared());
    queue.load(cache,"test","v1",1,grid);
    queue.cancel();
    require(!queue.pending() && !fs::exists(storage));
    auto finish=[&](const Grid& g,const char* revision,unsigned crc) {
        queue.load(cache,"test",revision,crc,g);
        require(queue.pending() && !cache.valid());
        const auto deadline=Clock::now()+std::chrono::seconds(5);
        for(unsigned i=0;queue.pending() && Clock::now()<deadline;++i) {
            queue.advance({double(i%2)*512,0,0},(i%2)*kPi,5);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(!queue.pending() && queue.prepared() && !cache.valid());
        require(!queue.adopt_on_cut(cache,"test",revision,crc,40./3.6));
        require(!queue.adopt_on_cut(cache,"test",revision,crc,-15));
        require(!queue.adopt_on_cut(cache,"test","stale",crc,0));
        require(!queue.adopt_on_cut(cache,"other",revision,crc,0));
        require(!queue.adopt_on_cut(cache,"test",revision,crc+1,0));
        require(queue.prepared() && !cache.valid());
        require(queue.adopt_on_cut(cache,"test",revision,crc,2));
        require(cache.valid() && !queue.pending() && !queue.prepared());
        TransferCache duplicate;
        require(!queue.adopt_on_cut(duplicate,"test",revision,crc,0));
        queue.load(cache,"test",revision,crc,g);
        require(cache.valid() && !queue.pending());
    };
    finish(grid,"v1",1);
    const auto slot=fs::directory_iterator(storage)->path();
    require(slot.extension()==".fztr" && !fs::exists(grid.preview_transfer));
    // Drop every solver and in-memory result to require a disk hit.
    queue.trim();
    queue.load(cache,"test","v1",1,grid);
    require(cache.valid() && !queue.pending());
    queue.load(cache,"other","v1",1,grid);
    require(!cache.valid() && queue.pending());
    queue.cancel();
    queue.load(cache,"test","edited",1,edited);
    require(!cache.valid() && queue.pending());
    queue.cancel();
    // Same ID and revision, different geometry, same storage slot.
    finish(edited,"v1",17);
    queue.trim();
    queue.load(cache,"test","v1",17,edited);
    require(cache.valid() && !queue.pending());
    auto expected=full.encode("test","v1",17);
    TransferCache ref;
    ref.decode(expected,"test","v1",17);
    Bytes a(256*256*4),b(a);
    ref.extract(0,0,0,a.data());
    cache.extract(0,0,0,b.data());
    require(ref.valid() && a==b);
    // An authored sidecar remains authoritative even when invalid.
    fs::copy_file(slot,grid.preview_transfer);
    queue.load(cache,"test","v1",1,grid);
    require(cache.status()==Status::Mismatch && !queue.pending());
    require(fs::remove(grid.preview_transfer));
    fs::resize_file(slot,0);
    auto lock=slot;
    lock+=".lock";
    require(fs::create_directory(lock));
    finish(grid,"v1",1); // A busy writer cannot invalidate a memory-only result.
    require(fs::file_size(slot)==0 && fs::remove(lock));
    queue.trim();
    // Block AtomicFile's temporary destination. Neither the existing slot
    // nor the obstruction may be removed when opening the write fails.
    auto blocked=slot;
    blocked+=".tmp";
    require(fs::create_directory(blocked));
    finish(grid,"v1",1);
    require(fs::file_size(slot)==0 && !fs::exists(lock) && fs::remove(blocked));
    queue.trim();
    finish(grid,"v1",1);
    queue.trim();
    queue.load(cache,"test","v1",1,grid);
    require(cache.valid() && !queue.pending());
    require(fs::remove(slot) && fs::remove(storage));
    queue.trim();
    finish(grid,"v1",1);
    queue.trim();
    // A hard-linked scratch destination must never truncate an authored
    // sidecar. Filesystems may not support hard links, so keep this optional.
    auto original=scratch/"author.fztr";
    fs::rename(slot,original);
    std::error_code ec;
    fs::create_hard_link(original,blocked,ec);
    if(!ec) {
        finish(edited,"v1",17);
        require(!fs::exists(slot) && fs::equivalent(blocked,original));
        ref.load_file(original,"test","v1",1);
        require(ref.valid() && fs::remove(blocked));
    }
    require(fs::remove(original) && fs::remove(storage) && fs::remove(scratch));
    std::cout<<"[PASS] Transfer queue pause, cancellation, reuse, neighbour edits, disk revisit, collision and recovery\n";
}

void preview(const fs::path& folder) {
    auto bundle=load_map_bundle(preview_map(folder.string()),{});
    const auto& mesh=bundle->mesh;
    auto bytes=generate(mesh,bundle->light);
    TransferCache cache;
    cache.decode(bytes,mesh.map_id,mesh.map_revision,mesh.crc32);
    if(!cache.valid()) throw std::runtime_error("Invalid generated preview cache");
    // Never replace a user's supplied cache or original map.
    const auto dest=folder/"scene.fztr";
    if(fs::symlink_status(dest).type()!=fs::file_type::not_found)
        throw std::runtime_error("Preview cache already exists");
    const auto tmp=folder/("transfer-"+std::to_string(Clock::now().time_since_epoch().count())+".tmp");
    std::ofstream out(tmp,std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    out.close();
    if(!out) throw std::runtime_error("Cannot write preview cache");
    fs::copy_file(tmp,dest,fs::copy_options::none);
    fs::remove(tmp);
}

void attach(const fs::path& input,const fs::path& output) {
    if(fs::symlink_status(output).type()!=fs::file_type::not_found)
        throw std::runtime_error("Output already exists");
    MapLibrary library("build/scratch/transfer-author");
    const auto map=library.prepare(input);
    if(parse_json(map->source).has("lightingTransfer"))
        throw std::runtime_error("Use the original source without lightingTransfer");
    auto bundle=load_map_bundle(map->desc,{});
    const auto& mesh=bundle->mesh;
    const auto bytes=generate(mesh,bundle->light);
    constexpr std::string_view field=R"(,"lightingTransfer":")";
    if(map->source.size()+field.size()+2*bytes.size()+1>map_limits::source_bytes)
        throw std::runtime_error("Map with lighting exceeds the source byte limit");
    std::string copy=map->source;
    const auto end=copy.rfind('}');
    copy.resize(end);
    copy+=field;
    for(auto byte:bytes) {
        constexpr auto digits="0123456789abcdef";
        copy.push_back(digits[byte>>4]);
        copy.push_back(digits[byte&15]);
    }
    copy.push_back('"');
    copy.append(map->source,end);

    // Exercise the normal importer before publishing a new, immutable copy.
    const auto tmp=map->directory/"attached.json";
    std::ofstream out(tmp,std::ios::binary);
    out.write(copy.data(),copy.size());
    out.close();
    if(!out) throw std::runtime_error("Cannot stage attached map");
    const auto saved=library.prepare(tmp);
    TransferCache cache;
    cache.load_file(saved->directory/"scene.fztr",mesh.map_id,mesh.map_revision,mesh.crc32);
    if(!cache.valid() || saved->source!=copy || saved->canonical!=map->canonical || saved->hash!=map->hash)
        throw std::runtime_error("Attached map or lighting identity mismatch");
    fs::copy_file(tmp,output,fs::copy_options::none);
    fs::remove(tmp);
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
    if(argc==4 && std::string_view(argv[1])=="--attach") {
        attach(argv[2],argv[3]);
        return 0;
    }
    if(argc==3 && std::string_view(argv[1])=="--preview") {
        preview(argv[2]);
        return 0;
    }
    const bool check=argc>1 && std::string_view(argv[1])=="--check";
    if(check) verify_queue();
    if(argc<=1+check) throw std::runtime_error("Usage: forzero_transfer [--check] scene.fzmb ...");
    for(int i=1+check;i<argc;++i) bake(argv[i],check);
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
