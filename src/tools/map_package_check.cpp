#include "world/map_manager.hpp"
#include "world/map_import.hpp"
#include "world/map_limits.hpp"
#include "tools/map_library_check.hpp"
#include "tools/map_traffic_check.hpp"
#include "race/time_trial.hpp"
#include "sim/rider.hpp"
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
#include <thread>

using namespace forzero;
namespace fs = std::filesystem;
namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void check_checksums() {
    check(crc32_bytes("123456789",9)==0xcbf43926u,"IEEE CRC32 vector");
    std::uint8_t bytes[1050];
    for(std::size_t i=0;i<sizeof(bytes);++i) bytes[i]=std::uint8_t(i*131+i/7);
    for(int start=0;start<16;++start) {
        std::uint32_t bits=0xffffffffu;
        const auto* p=bytes+start;
        for(int n=0;n<=1025;++n) {
            const int split=(n*37)%(n+1);
            auto crc=crc32_update(0xffffffffu,p,split);
            check(bits==crc32_update(crc,p+split,n-split) && bits==crc32_update(0xffffffffu,p,n) &&
                  bits==crc32_detail::portable(0xffffffffu,p,n),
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

void check_sign_pages(const SignPack& source,const SignPack& paged) {
    std::size_t next=0;
    for(const auto& group:source.groups) {
        std::size_t layer=0,vertex=0,index=0;
        const auto bytes=std::size_t(group.width)*group.height*(group.is_mask?1:4);
        std::vector<std::uint8_t> expected(bytes),actual(bytes);
        while(layer<group.layer_count) {
            const auto& page=paged.groups.at(next++);
            check(page.layer_count && page.layer_count<=group.layer_count-layer &&
                  page.width==group.width && page.height==group.height && page.is_mask==group.is_mask,
                  "sign page dimensions");
            for(unsigned i=0;i<page.layer_count;++i) {
                group.copy_rows(expected.data(),(layer+i)*group.height,group.height);
                page.copy_rows(actual.data(),i*group.height,group.height);
                check(expected==actual,"sign page texel order");
            }
            for(auto i:page.indices)
                check(group.indices.at(index++)==i+vertex/15,"sign page index order");
            for(auto v:page.vertices) {
                check(group.vertices.at(vertex)==v+(vertex%15==14?float(layer):0.f),"sign page vertex order");
                ++vertex;
            }
            layer+=page.layer_count;
        }
        check(index==group.indices.size() && vertex==group.vertices.size(),"incomplete sign geometry");
    }
    check(next==paged.groups.size(),"extra sign page");
}

void check_signs(const MapDescriptor& map,const fs::path& folder) {
    using namespace baked;
    check(fs::create_directory(folder),"sign scratch");
    fs::copy_file(fs::path(map.mesh_path).parent_path()/"props.fzpr",folder/"props.fzpr");
    auto good=load_map_bundle(map,{});
    // Damage offsets refer to the stored group, independent of runtime paging.
    SignPack source;
    RadianceGrid light;
    Pairing pairing;
    double io=0,decode_ms=0,grid=0;
    baked::load(map.mesh_path,light,source,pairing,nullptr,io,decode_ms,grid);
    check_sign_pages(source,good->signs);
    const auto& groups=source.groups;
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
    check_sign_pages(source,load_map_bundle(test,{})->signs);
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
    // Even a well-formed file must match the revision of the selected mesh.
    const char saved_revision=bytes[44];
    auto write_revision=[&](char first) {
        bytes[44]=first;
        const auto crc=crc32_bytes(bytes.data()+12,bytes.size()-12);
        std::memcpy(bytes.data()+8,&crc,4);
        write(bytes.size());
    };
    write_revision(saved_revision=='x'?'y':'x');
    reject(bad,"Map package mismatch");
    write_revision(saved_revision);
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
    // Test identical geometry under an unrelated identity. The rule word, not the
    // spelling of the campus, selects the solver and the enabled activities.
    {
        std::uint32_t original=0;
        std::memcpy(&original,bytes.data()+160,4);
        auto with_features=[&](std::uint32_t flags) {
            std::memcpy(bytes.data()+160,&flags,4);
            const auto crc=crc32_bytes(bytes.data()+12,bytes.size()-12);
            std::memcpy(bytes.data()+8,&crc,4);
            write(bytes.size());
        };
        with_features(0);
        reject(bad,"FZWQ missing world features");
        with_features(2u<<24);
        reject(bad,"FZWQ unsupported world features");
        with_features((1u<<24)|(1u<<23));
        reject(bad,"FZWQ unsupported world features");
        with_features((1u<<24)|(1u<<5)|(1u<<6));
        reject(bad,"FZWQ conflicting world features");
        with_features(1u<<24);
        const MapWorldQuery disabled(path.string());
        check(!disabled.terrain_wind_shelter() && !disabled.features().grass_drop() &&
              !disabled.features().long_detours(),"disabled rules inferred from ID");
        const char saved=bytes[12];
        bytes[12]='x';
        with_features(original);
        const MapWorldQuery renamed(path.string());
        check(renamed.campus()!=map.id && renamed.terrain_wind_shelter() && renamed.features().grass_drop() &&
              renamed.features().long_detours() && renamed.features().round_trunks(),"rule selection changed with ID");
        bytes[12]=saved;
        with_features(original);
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

void check_fzwq_v3(const MapDescriptor& whut, const fs::path& scratch_dir) {
    std::ifstream input(whut.world_path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(input)), {});
    check(bytes.size() > 168u, "whut FZWQ truncated");
    std::uint32_t ver = 0;
    std::memcpy(&ver, bytes.data() + 4, 4);
    check(ver == 3u, "expected whut FZWQ v3");

    // Verify valid v3 parses lean/taper frustum profiles on a known north-campus tree.
    {
        MapWorldQuery world(whut.world_path);
        const auto c_low = world.tree_circle_at(1267.5030916114144, -856.2987380436042, 0.35);
        const auto c_high = world.tree_circle_at(1267.5030916114144, -856.2987380436042, 1.05);
        check(c_low && c_high, "missing whut tree frustum");
        const double shift = std::hypot(c_high->x - c_low->x, c_high->z - c_low->z);
        check(shift > 0.04 && c_high->r < c_low->r, "expected leaning tapered whut tree profile");
    }

    // Locate Section 16 offset by walking from header (validates v3 -> v2 downgrade compatibility too).
    auto rd_u32 = [&](std::size_t p) { std::uint32_t v = 0; std::memcpy(&v, bytes.data() + p, 4); return v; };
    std::size_t off = 168 + std::size_t(rd_u32(164)) * 120; // spawns
    off += 4 + std::size_t(rd_u32(off)) * 8; // heights
    const std::uint32_t nr = rd_u32(off); off += 4;
    for (std::uint32_t i = 0; i < nr; ++i) {
        const std::uint32_t np = rd_u32(off + 12);
        off += 16 + std::size_t(np) * 16;
    }
    off += 4 + std::size_t(rd_u32(off)) * 40; // water boxes
    for (int k = 0; k < 2; ++k) {
        const std::uint32_t nc = rd_u32(off); off += 4;
        for (std::uint32_t i = 0; i < nc; ++i) { off += 32; off += 4 + std::size_t(rd_u32(off)) * 16; }
    }
    { const std::uint32_t nc = rd_u32(off); off += 4;
      for (std::uint32_t i = 0; i < nc; ++i) { off += 32; off += 4 + std::size_t(rd_u32(off)) * 16; } }
    off += 4 + std::size_t(rd_u32(off)) * 48; // paved tris
    off += 4 + std::size_t(rd_u32(off)) * 40; // cliffs
    off += 4 + std::size_t(rd_u32(off)) * 72; // bridges
    off += 4 + std::size_t(rd_u32(off)) * 136; // decks
    off += 4 + std::size_t(rd_u32(off)) * 80; // footprints
    { const std::uint32_t nl = rd_u32(off); off += 4;
      for (std::uint32_t i = 0; i < nl; ++i) {
          off += 48;
          const std::uint32_t rc = rd_u32(off); off += 4;
          for (std::uint32_t k = 0; k < rc; ++k) off += 4 + std::size_t(rd_u32(off)) * 16;
      } }
    const std::uint32_t n_trees = rd_u32(off); off += 4 + std::size_t(n_trees) * 24;
    off += 4 + std::size_t(rd_u32(off)) * 24; // puddles
    off += 4 + std::size_t(rd_u32(off)) * 80; // tunnels (v2)
    const std::size_t sec16 = off;
    check(sec16 + 4 + std::size_t(n_trees) * 16 == bytes.size(), "unexpected FZWQ v3 section 16 layout");

    auto write_and_reject = [&](std::vector<char>& buf, const char* expected) {
        const auto crc = crc32_bytes(buf.data() + 12, buf.size() - 12);
        std::memcpy(buf.data() + 8, &crc, 4);
        const auto out = scratch_dir / "v3_test.fzwq";
        if (!std::ofstream(out, std::ios::binary).write(buf.data(), buf.size()))
            throw std::runtime_error("Cannot write v3 test file");
        auto desc = whut;
        desc.world_path = out.string();
        reject(desc, expected);
    };

    // 1. Backwards-compatible v2 parse (strip section 16, set version=2).
    {
        std::vector<char> v2(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(sec16));
        const std::uint32_t two = 2u;
        std::memcpy(v2.data() + 4, &two, 4);
        const auto crc = crc32_bytes(v2.data() + 12, v2.size() - 12);
        std::memcpy(v2.data() + 8, &crc, 4);
        const auto out = scratch_dir / "v2_compat.fzwq";
        if (!std::ofstream(out, std::ios::binary).write(v2.data(), v2.size()))
            throw std::runtime_error("Cannot write v2 compat file");
        MapWorldQuery w2(out.string());
        const auto c0 = w2.tree_circle_at(1267.5030916114144, -856.2987380436042, 0.35);
        const auto c1 = w2.tree_circle_at(1267.5030916114144, -856.2987380436042, 1.05);
        check(c0 && c1 && std::abs(c1->x - c0->x) < 1e-9 && std::abs(c1->r - c0->r) < 1e-9,
              "v2 fallback should have upright constant-radius trunks");
    }

    // 2. Profile count mismatch.
    {
        auto bad = bytes;
        const std::uint32_t wrong = n_trees - 1;
        std::memcpy(bad.data() + sec16, &wrong, 4);
        write_and_reject(bad, "FZWQ tree profile count mismatch");
    }

    // 3. Invalid NaN lean.
    {
        auto bad = bytes;
        const float nan = std::numeric_limits<float>::quiet_NaN();
        std::memcpy(bad.data() + sec16 + 4, &nan, 4);
        write_and_reject(bad, "FZWQ invalid tree profile");
    }

    // 4. Truncated section 16.
    {
        std::vector<char> bad(bytes.begin(), bytes.end() - 8);
        write_and_reject(bad, "FZWQ invalid record count");
    }
}
void check_preview(const std::string& folder, bool deck_fixture) {
    const auto params=load_sim_params("assets/physics/ride.json");
    auto loaded=load_map_bundle(preview_map(folder),params.flyover_clearance);
    auto& world=*loaded->world;
    check(world.preview() && !world.spawns().empty(),"preview world identity");
    check(world.features().strict_height() && world.features().road_recovery() &&
          world.features().sprint_gold() && !world.features().bus_routes(),"authored map features");
    check(make_starter_route(world).gates.empty(),"unrelated official gates in authored map");
    check(loaded->mesh.find("terrain") && loaded->mesh.find("road") && loaded->mesh.find("bike_frame"),
          "missing preview geometry");
    TimeTrialSession trial;
    auto rider=make_cyclist(world);
    for (const auto& pose:world.spawns()) {
        relocate_rider(rider,{pose.x,world.ride_elevation(pose.x,pose.z)+kRoadY,pose.z},pose.heading,params);
        check(trial.return_to_road(rider,world,params),"return to author road failed");
        check(world.safe_to_ride(rider.position.x,rider.position.z,true,false),"unsafe preview reset");
    }
    if (deck_fixture) {
        const auto ground=world.ride_elevation(0,0);
        world.add_obstacle_footprint(.39,.59,.04,.10,0,ground+2);
        for (double lean:{-.4,0.,.4}) {
            relocate_rider(rider,{0,ground+kRoadY,0},0,params);
            rider.speed=8;
            rider.lean=lean;
            move_cyclist(rider,{},params.clock.physics_step,false,0,0,params.weather_for("day"),
                         RideMode::Standard,true,world,params);
            check((rider.speed==0)==(lean>0),"authored solid and banked shoulder");
        }
        world.clear_dynamic_obstacles();
        const auto deck=world.flyover_at(0,0);
        check(deck && *deck>world.ride_elevation(0,0)+2,"missing deck clearance");
        check(world.surface_kind_at(0,0,true,false)=="gravel" &&
              world.surface_kind_at(0,0,true,true)=="paved","bridge road layers");
        check(world.safe_to_ride(0,0,true,false),"blocked underpass");
        check(world.water_hazard_at(-90,0,{}) && !world.water_hazard_at(-90,0,deck),"water layers");
        check(world.cliff_hazard_at(107,102,0,{}) && !world.cliff_hazard_at(90,102,0,{}),"cliff bounds");
        for (const auto& [kind,p] : {std::pair{"water",Vec3{-90,0,0}},std::pair{"cliff",Vec3{107,0,102}}}) {
            rider.position=p;
            rider.recovery_origin=p;
            rider.hazard=kind;
            check(trial.recover_hazard(rider,world,params,false) && !rider.hazard &&
                  world.safe_to_ride(rider.position.x,rider.position.z,true,false),"preview hazard recovery");
        }
    }
    std::cout<<"[PASS] "<<world.campus()<<"@"<<world.map_revision()<<" spawns="<<world.spawns().size()
             <<" rotation="<<world.preview_rotation()<<"\n";
}
} // namespace

// Opt-in stress run. Install distinct, valid revisions using the same converter,
// then time only the index open. Never point this at a live player profile.
static void check_catalog(const fs::path& sample,const fs::path& root) {
    using Clock=std::chrono::steady_clock;
    check(fs::create_directory(root),"catalog stress needs a new directory");
    auto raw=parse_json_file(sample.string());
    const auto draft=root/"draft.json";
    const auto start=Clock::now();
    {
        MapLibrary library(root);
        library.load(true);
        for(std::size_t i=0;i<map_limits::revisions;++i) {
            raw.set("mapRevision",JsonValue::make_string("test"+std::to_string(i)));
            std::ofstream(draft,std::ios::binary)<<to_json_string(raw);
            check(library.install(library.prepare(draft)),"catalog revision install");
            library.release_inactive({});
            if((i+1)%100==0) std::cout<<"[catalog] installed "<<i+1<<std::endl;
        }
        check(fs::is_empty(root/".map-cache"),"inactive installs retained after release");
    }
    const auto reopen=Clock::now();
    MapLibrary library(root);
    library.load(true);
    const auto end=Clock::now();
    check(library.maps().size()==map_limits::revisions,"catalog size");
    for(auto& map:library.maps())
        check(map->deferred && map->source.empty() && map->courses.empty(),"eager catalog load");
    check(fs::is_empty(root/".map-cache"),"world compiled during index load");
    for(auto& map:{library.maps().front(),library.maps().back()})
        check(!resolve_local_map(map)->courses.empty(),"course missing on demand");
    std::cout<<"[PASS] "<<library.maps().size()<<" installed revisions, index="<<library.snapshot().size()
             <<" B, install="<<std::chrono::duration<double>(reopen-start).count()
             <<" s, reopen="<<std::chrono::duration<double,std::milli>(end-reopen).count()<<" ms\n";
}

int main(int argc,char** argv) try {
    if(argc==4 && std::string(argv[1])=="--capacity") {
        const fs::path suite=argv[2],root=argv[3];
        check(fs::create_directory(root),"capacity test needs a new directory");
        MapLibrary library(root);
        for(auto name:{"district","switchbacks","stone-yard","quarry-grid"}) {
            const auto begin=std::chrono::steady_clock::now();
            auto map=library.prepare(suite/(std::string(name)+".json"));
            check(map->desc.id.starts_with(std::string(name)+"@") && !map->courses.empty(),"capacity map identity");
            if(std::string_view(name)=="district")
                check(map->sites.size()==map_limits::courier_sites && map->desc.traffic &&
                      map->courses.size()>=map_limits::courses,"district lost traffic, deliveries or courses");
            if(std::string_view(name)=="switchbacks")
                check(map->courses.front().route.gates.size()==map_limits::gates,"long course lost gates");
            check_preview(map->directory.string(),false);
            check(library.install(map),"install capacity map");
            std::cout<<"[PASS] "<<name<<" source="<<map->source.size()<<" B, canonical="<<map->canonical.size()
                     <<" B, import and preview="
                     <<std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()<<" s"<<std::endl;
        }
        return 0;
    }
    if(argc==4 && std::string(argv[1])=="--catalog") {check_catalog(argv[2],argv[3]);return 0;}
    if(argc==3 && std::string(argv[1])=="--map-traffic") {check_map_traffic(argv[2]);return 0;}
    if(argc==3 && std::string(argv[1])=="--library") {check_library(argv[2]);return 0;}
    if(argc==4 && std::string(argv[1])=="--compile") {
        fs::create_directories(argv[3]);
        std::ifstream file(argv[2],std::ios::binary);
        auto data=compile_map(std::string(std::istreambuf_iterator<char>(file),{}),argv[3]);
        check_preview(argv[3],false);
        return 0;
    }
    if (argc>1) {
        if ((argc!=3 && argc!=4) || std::string(argv[1])!="--preview" ||
            (argc==4 && std::string(argv[3])!="--deck-fixture"))
            throw std::runtime_error("Use --preview <folder> [--deck-fixture]");
        check_preview(argv[2],argc==4);
        return 0;
    }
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
    const auto path=fs::temp_directory_path()/("fz-revision-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".fzwq");
    check(!fs::exists(path),"world scratch");
    try {
        std::ofstream(path,std::ios::binary)<<"{\"id\":\"sample\"}";
        reject(select_start_map(maps,dam.id,"","",path.string()),"Expected an FZWQ world file");
        for (std::uint32_t version : {1u,2u}) {
            std::array<char,56> header{};
            std::memcpy(header.data(),"FZMS",4);
            std::memcpy(header.data()+4,&version,4);
            std::ofstream(path,std::ios::binary).write(header.data(),header.size());
            reject(select_start_map(maps,dam.id,"",path.string(),""),"Unsupported mesh pack version");
        }
        check_world_stream(select_start_map(maps,"shunde2","","",""),path);
    } catch (...) { fs::remove(path); throw; }
    fs::remove(path);
    const auto folder=fs::path(path).replace_extension(".scene");
    check(fs::create_directory(folder),"scene scratch");
    try {
        check_baked(dam,folder);
        check_signs(select_start_map(maps,"shunde","","",""),folder/"signs");
        check_fzwq_v3(select_start_map(maps,"whut","","",""),folder);
    }
    catch(...) { fs::remove_all(folder); throw; }
    fs::remove_all(folder);
    std::cout<<"[PASS] Eight map pairs, ordered cells, FZMB and FZWQ v1/v2/v3 corruption, retry and v4 fallback\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
