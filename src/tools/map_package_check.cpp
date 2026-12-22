#include "world/map_manager.hpp"
#include "core/json.hpp"
#include "core/crc32.hpp"
#include "core/read_only_file.hpp"
#include "render/baked_scene.hpp"
#include "world/cell_index.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs = std::filesystem;
namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void check_checksums() {
    check(crc32_bytes("123456789",9)==0xcbf43926u,"IEEE CRC32 vector");
    std::uint8_t bytes[321];
    for(std::size_t i=0;i<sizeof(bytes);++i) bytes[i]=std::uint8_t(i*131+i/7);
    for(int start=0;start<16;++start) {
        std::uint32_t bits=0xffffffffu;
        const auto* p=bytes+start;
        for(int n=0;n<=301;++n) {
            const int split=(n*37)%(n+1);
            auto crc=crc32_update(0xffffffffu,p,split);
            check(bits==crc32_update(crc,p+split,n-split) && bits==crc32_update(0xffffffffu,p,n),
                  "unaligned incremental CRC32");
            bits^=p[n];
            for(int bit=0;bit<8;++bit) bits=(bits>>1)^((bits&1)?0xedb88320u:0);
        }
    }
}

void check_cells() {
    using Bounds=CellIndex::Bounds;
    const auto at=[](const CellIndex& cells,int x,int z,std::initializer_list<unsigned> ids) {
        const auto rows=cells.at(CellIndex::key(x,z));
        check(std::equal(rows.begin(),rows.end(),ids.begin(),ids.end()),"spatial candidate order changed");
    };
    for(int far:{4,10000000}) {
        CellIndex cells;
        const Bounds boxes[]={{-2,0,-3,2},{-1,0,0,0},{-2,3,-1,1},{far,far,4,4}};
        cells.build(4,[&](auto i){return boxes[i];});
        at(cells,-1,0,{0,1,2});
        at(cells,-2,-3,{0});
        at(cells,1,0,{2});
        at(cells,far,4,{3});
        at(cells,far+1,4,{});
        cells.append({-1,1,-1,1},4);
        cells.append({0,0,-9,1},5);
        at(cells,0,0,{0,1,2,4,5});
        at(cells,0,-9,{5});
        cells.clear_appended(4);
        at(cells,0,0,{0,1,2});
        at(cells,0,-9,{});
        at(cells,far,4,{3});
        cells.build(2,[&](auto i){return boxes[i];});
        at(cells,far,4,{});
        at(cells,-1,0,{0,1});
        cells.build(0,[](auto){return Bounds{};});
        check(cells.empty(),"stale spatial index");
    }
    CellIndex cells;
    cells.build(2,[](auto i) { return i?Bounds{0,0,0,0}:Bounds{INT32_MIN,INT32_MAX,1,0}; });
    at(cells,0,0,{1});
    const Bounds huge{INT32_MIN,INT32_MAX,0,0};
    for(bool dynamic:{false,true}) {
        try {
            if(dynamic) cells.append(huge,0);
            else cells.build(1,[&](auto){return huge;});
        } catch(const std::runtime_error& e) {
            if(std::string(e.what())=="Spatial index overflow") continue;
            throw;
        }
        throw std::runtime_error("oversized spatial index accepted");
    }
}

void reject(const MapDescriptor& desc, const std::string& error) {
    std::string reason;
    try { load_map_bundle(desc, {}); }
    catch (const std::runtime_error& e) { reason=e.what(); }
    if (!reason.starts_with(error))
        throw std::runtime_error("Expected "+error+" for "+desc.id+", got "+(reason.empty()?"success":reason));
    MapAsyncLoader loader;
    loader.start(desc);
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while (loader.state()==AsyncLoadState::Loading && std::chrono::steady_clock::now()<end)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(loader.state()==AsyncLoadState::Failed && loader.error()==reason && !loader.take_ready(),
          "async validation differed from startup");
}

struct DamagedScene {
    MapDescriptor test;
    std::span<const std::uint8_t> input;
    void write(std::span<const std::uint8_t> bytes) const {
        if(!std::ofstream(test.mesh_path,std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()),bytes.size()))
            throw std::runtime_error("Cannot write FZMB test case");
    }
    void operator()(std::size_t offset,auto value,const char* error,bool repair=true) const {
        check(offset+sizeof(value)<=input.size(),"fixture offset");
        std::vector<std::uint8_t> bytes(input.begin(),input.end());
        std::memcpy(bytes.data()+offset,&value,sizeof(value));
        if(repair) {
            constexpr auto begin=offsetof(baked::Header,source_crc);
            const auto crc=crc32_bytes(bytes.data()+begin,bytes.size()-begin);
            std::memcpy(bytes.data()+offsetof(baked::Header,crc),&crc,sizeof(crc));
        }
        write(bytes);
        reject(test,error);
    }
};

void check_signs(const MapDescriptor& map,const fs::path& folder) {
    using namespace baked;
    check(fs::create_directory(folder),"sign scratch");
    fs::copy_file(fs::path(map.mesh_path).parent_path()/"props.fzpr",folder/"props.fzpr");
    auto good=load_map_bundle(map,{});
    const auto& groups=good->signs.groups;
    const auto it=std::find_if(groups.begin(),groups.end(),[](const auto& g){return !g.row_offsets.empty();});
    check(it!=groups.end(),"expected compressed sign fixture");
    const auto& g=*it;
    auto test=map;
    test.mesh_path=(folder/"scene.fzmb").string();
    DamagedScene corrupt{test,g.source->bytes()};
    const auto pixels=std::size_t(g.pixels.data()-corrupt.input.data());
    const auto header=pixels-sizeof(Sign);
    const auto vertices=pixels+g.pixels.size();
    const auto indices=vertices+g.vertices.size()*sizeof(float);
    corrupt(header+offsetof(Sign,width),UINT32_MAX,"Invalid FZMB sign dimensions");
    corrupt(header+offsetof(Sign,indices),0u,"Invalid FZMB sign geometry");
    corrupt(header+offsetof(Sign,encoded),1u,"Invalid sign row count");
    corrupt(pixels,std::uint16_t(0),"Invalid sign run");
    corrupt(pixels,std::uint16_t(0xffff),"Invalid sign run");
    corrupt(vertices+14*sizeof(float),float(g.layer_count),"Invalid FZMB sign texture layer");
    corrupt(vertices+14*sizeof(float),0.5f,"Invalid FZMB sign texture layer");
    corrupt(indices,UINT32_MAX,"Invalid FZMB sign vertex index");
    corrupt.write(corrupt.input);
    check(load_map_bundle(test,{})->signs.groups.size()==groups.size(),"sign retry without source files");
}

void check_baked(const MapDescriptor& map,const fs::path& folder) {
    using namespace baked;
    const auto root=fs::path(map.mesh_path).parent_path();
    const auto source=root/"scene.fzmesh";
    auto v4=map;
    v4.mesh_path=source.string();
    check(!load_map_bundle(v4,{})->mesh.baked,"v4 fallback");
    auto valid=load_map_bundle(map,{});
    check(valid->mesh.baked,"missing baked map");
    const auto& meshes=valid->mesh.submeshes;
    auto first=std::find_if(meshes.begin(),meshes.end(),[](const auto& sm) {
        return !sm.chunks.empty() && sm.vertex_count<65535 && sm.view.short_indices && !sm.view.attributes.empty();
    });
    check(first!=meshes.end(),"expected packed and chunked map geometry");
    const auto& view=first->view;
    auto input=view.owner->bytes();
    Header h{};
    std::memcpy(&h,input.data(),sizeof(h));
    const auto vertices=std::size_t(view.vertices.data()-input.data());
    const auto indices=std::size_t(view.indices.data()-input.data());
    const auto chunks=vertices-first->chunks.size()*sizeof(Chunk);
    const auto part=chunks-sizeof(Part);
    const auto keys=sizeof(Header)+std::size_t(h.cover_size)*h.cover_size+h.lamps*12;
    const auto words=keys+h.keys*sizeof(std::uint64_t);
    check(h.keys && h.words>h.keys*RadianceGrid::kHeader,"expected nonempty grid fixture");

    auto test=map;
    test.mesh_path=(folder/"scene.fzmb").string();
    for(const auto* name:{"props.fzpr","signs.fzsg","scene.fzmesh"}) fs::copy_file(root/name,folder/name);
    DamagedScene corrupt{test,input};
    corrupt.write(input.first(12));
    reject(test,"Invalid FZMB section length");
    corrupt.write(input.first(input.size()-1));
    reject(test,"FZMB CRC32 mismatch");
    corrupt(offsetof(Header,format),version+1,"Invalid FZMB magic or version");
    corrupt(offsetof(Header,crc),h.crc^1u,"FZMB CRC32 mismatch",false);
    corrupt(offsetof(Header,world_crc),h.world_crc^1u,"Map package mismatch");
    corrupt(offsetof(Header,source_crc),h.source_crc^1u,"Map package mismatch");
    corrupt(offsetof(Header,props_crc),h.props_crc^1u,"Map package mismatch");
    corrupt(offsetof(Header,signs_crc),h.signs_crc^1u,"Map package mismatch");
    corrupt(offsetof(Header,bounds),std::numeric_limits<float>::infinity(),"Invalid FZMB map bounds");
    corrupt(offsetof(Header,cover_x),std::numeric_limits<float>::quiet_NaN(),"Invalid FZMB cover origin");
    corrupt(offsetof(Header,tyre_radius),0.f,"Invalid FZMB tyre radius");
    corrupt(offsetof(Header,cover_size),UINT32_MAX,"Invalid FZMB cover size");
    corrupt(offsetof(Header,meshes),UINT32_MAX,"Invalid FZMB mesh count");
    corrupt(offsetof(Header,keys),UINT32_MAX,"Invalid FZMB grid size");
    corrupt(keys,UINT64_MAX,"Invalid baked grid key");
    corrupt(words,UINT32_MAX,"Invalid baked grid row");
    const auto mask=words+4*(h.keys*RadianceGrid::kHeader-1);
    std::uint32_t bits;
    std::memcpy(&bits,input.data()+mask,sizeof(bits));
    corrupt(mask,bits^1u,"Invalid baked grid mask");
    corrupt(part+offsetof(Part,vertices),UINT32_MAX,"Invalid FZMB buffer size");
    corrupt(part+offsetof(Part,uvs),UINT32_MAX,"Invalid FZMB attribute table");
    corrupt(part+offsetof(Part,chunks),UINT32_MAX,"Invalid FZMB chunk count");
    corrupt(part+offsetof(Part,lo),std::numeric_limits<float>::infinity(),"Invalid FZMB non-finite");
    corrupt(chunks+offsetof(Chunk,first),1u,"Invalid FZMB draw range");
    corrupt(chunks+offsetof(Chunk,count),0u,"Invalid FZMB draw range");
    corrupt(chunks+offsetof(Chunk,base),first->vertex_count,"Invalid FZMB draw range");
    corrupt(chunks+offsetof(Chunk,base),1u,"Invalid FZMB draw range");
    corrupt(vertices+12,UINT32_MAX,"Invalid FZMB attribute index");
    corrupt(indices,std::uint16_t(65535),"Invalid FZMB vertex index");
    corrupt.write(input);
    check(load_map_bundle(test,{})->mesh.baked,"retry after damaged FZMB");
}

void check_world_stream(const MapDescriptor& map,const fs::path& path) {
    std::ifstream input(map.world_path,std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(input)),{});
    check(bytes.size()>1024*1024,"expected large terrain fixture");
    auto bad=map;
    bad.world_path=path.string();
    auto write=[&](std::size_t len) {
        if (!std::ofstream(path,std::ios::binary).write(bytes.data(),len))
            throw std::runtime_error("Cannot write FZWQ test file");
    };
    write(163);
    reject(bad,"FZWQ header truncated");
    write(bytes.size()/2);
    reject(bad,"FZWQ terrain height count mismatch");
    for (std::size_t offset:{std::size_t(12),bytes.size()/2,bytes.size()-1}) {
        bytes[offset]^=1;
        write(bytes.size());
        reject(bad,"FZWQ CRC32 mismatch");
        bytes[offset]^=1;
    }
    std::uint32_t n=0;
    std::memcpy(&n,bytes.data()+164,4);
    const std::size_t heights=168+std::size_t(n)*120;
    check(heights+4<bytes.size(),"unexpected spawn table");
    for (auto offset:{std::size_t(164),heights}) {
        char saved[4];
        std::memcpy(saved,bytes.data()+offset,4);
        std::memset(bytes.data()+offset,0xff,4);
        const auto crc=crc32_bytes(bytes.data()+12,bytes.size()-12);
        std::memcpy(bytes.data()+8,&crc,4);
        write(bytes.size());
        reject(bad,offset==164?"FZWQ invalid spawn count":"FZWQ terrain height count mismatch");
        std::memcpy(bytes.data()+offset,saved,4);
    }
    std::atomic<bool> cancel{true};
    bool cancelled=false;
    try { MapWorldQuery attempt(map.world_path,{},&cancel); }
    catch (const std::runtime_error& e) { cancelled=std::string(e.what())=="World load cancelled"; }
    check(cancelled,"FZWQ ignored cancellation");
    cancel=false;
    check(MapWorldQuery(map.world_path,{},&cancel).campus()==map.id,"FZWQ retry");
}
} // namespace

int main() try {
    check_checksums();
    check_cells();
    auto maps=build_map_catalog();
    check(maps.size()==8,"incomplete catalog");
    for (const auto& map:maps) {
        const auto saved=select_start_map(maps,"",map.id,"","");
        check(saved.id==map.id && saved.available(),"failed to restore last map");
        const auto loaded=load_map_bundle(saved,{});
        check(loaded->mesh.map_id==map.id && loaded->world->campus()==map.id &&
              loaded->world->map_revision()==loaded->mesh.map_revision,"mismatched map");
    }
    const auto dam=select_start_map(maps,"tai-tam-tuk","whut","","");
    check(dam.id=="tai-tam-tuk","explicit map superseded by save");
    check(select_start_map(maps,"","obsolete","","").id==dam.id,"missing last map");
    bool unknown=false;
    try { select_start_map(maps,"obsolete","whut",dam.mesh_path,dam.world_path); }
    catch (const std::runtime_error& e) { unknown=std::string(e.what()).starts_with("Unknown map id"); }
    check(unknown,"unknown explicit map accepted");
    const auto london=select_start_map(maps,"bloomsbury","","","");
    reject(select_start_map(maps,dam.id,"",london.mesh_path,""),"Map package mismatch");
    reject(select_start_map(maps,dam.id,"","",london.world_path),"Map world mismatch");
    reject(select_start_map(maps,dam.id,"",london.mesh_path,london.world_path),"Map world mismatch");
    for (auto& map:maps) if (map.id==london.id) {
        map.world_path.clear();
        check(select_start_map(maps,"",london.id,"","").id==dam.id,"incomplete saved map");
        reject(select_start_map(maps,london.id,"","",""),"Incomplete map package");
        map=london;
        map.mesh_path.clear();
        reject(select_start_map(maps,london.id,"","",""),"Incomplete map package");
    }
    const auto legacy=select_start_map(maps,"","whut","","baselines/hk-dam-r5/world-tai-tam-tuk-r5.json");
    check(load_map_bundle(legacy,{})->world->campus()==dam.id,"explicit comparison world");
    // Give a temporary JSON world a different revision without corrupting a binary package.
    auto world=parse_json_file(legacy.world_path);
    world.set("mapRevision",JsonValue::make_string("other"));
    const auto path=fs::temp_directory_path()/("fz-revision-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".json");
    check(!fs::exists(path),"world scratch");
    try {
        std::ofstream(path)<<to_json_string(world);
        reject(select_start_map(maps,dam.id,"","",path.string()),"Map package mismatch");
        check_world_stream(select_start_map(maps,"shunde2","","",""),path);
    } catch (...) { fs::remove(path); throw; }
    fs::remove(path);
    const auto folder=fs::path(path).replace_extension(".scene");
    check(fs::create_directory(folder),"scene scratch");
    try {
        check_baked(dam,folder);
        check_signs(select_start_map(maps,"shunde","","",""),folder/"signs");
    }
    catch(...) { fs::remove_all(folder); throw; }
    fs::remove_all(folder);
    std::cout<<"[PASS] Eight map pairs, ordered cells, FZMB and FZWQ corruption, retry and v4 fallback\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
