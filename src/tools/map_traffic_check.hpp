#pragma once
#include "world/map_traffic.hpp"
#include "world/map_library.hpp"
#include "world/map_import.hpp"
#include "world/traffic_flow.hpp"
#include "sim/rider.hpp"
#include "render/place_dressing.hpp"
#include "race/playback.hpp"
#include "race/route_store.hpp"
#include <chrono>
#include <fstream>
#include <iostream>

namespace forzero {
inline void check_map_traffic(const std::filesystem::path& fixtures) {
    namespace fs=std::filesystem;
    using J=JsonValue;
    auto root=fixtures/"traffic-profile";
    auto expect=[](bool ok,const char* why){if(!ok) throw std::runtime_error(why);};
    auto reject=[](auto test,const char* why) {
        try {test();} catch(const std::exception& e){std::cout<<"[reject] "<<why<<" "<<e.what()<<"\n"; return;}
        throw std::runtime_error(why);
    };
    expect(fs::create_directory(root),"use a fresh profile");
    MapLibrary library(root);
    std::vector<MapDescriptor> catalog;
    auto save=[&](const J& j) {
        std::ofstream(root/"draft.json",std::ios::binary)<<to_json_string(j);
        return library.prepare(root/"draft.json");
    };
    for (bool left:{false,true}) {
        auto start=std::chrono::steady_clock::now();
        auto map=library.prepare(fixtures/(left?"riverworks-v3-lefthand-reverse.json":"harbor-v3-traffic-works.json"));
        auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::cout<<map->desc.id<<" "<<map->hash<<" prepare_ms="<<ms<<"\n";
        expect(map->desc.traffic && library.install(map),"v3 install");
        library.publish(catalog);
        auto bundle=load_map_bundle(map->desc,{});
        auto& world=*bundle->world;
        const auto doc=parse_json(map->canonical);
        auto traffic=ride_traffic(map->desc,world,true);
        reject([&]{ride_traffic(map->desc,world,false);},"missing pack");
        traffic.reset("off",{},false);
        expect(!traffic.density() && traffic.actors().empty(),"disabled");
        PlaceDressing dressing;
        dressing.prepare(world,BusRide{},{},map->sites);
        expect(!map->sites.empty() || dressing.instances.empty(),"unexpected place for an unmarked road");
        traffic.reset("standard",{},false,0,"course",3,320,-1,"day",0,720);
        expect(traffic.site_events().size()==1 && traffic.commute_band(0)==3,"authored work preset");
        const auto& site=traffic.site_events().front();
        const auto begin=site.epoch;
        traffic.sync_events(begin+5,1439);
        expect(site.lease.occupied(begin+5),"work occupancy");
        traffic.sync_events(begin+site.preset.duration+1,1);
        expect(!site.lease.occupied(begin+5),"work retirement");
        traffic.sync_events(begin+5,1439);
        expect(site.lease.occupied(begin+5) && traffic.commute_band(begin+5)==6,"rewound work");
        // A locally observed site outlives the calendar stop. Use the same
        // wheel sweep in each player's lane, including the reverse-side map.
        {
            auto rider=make_cyclist(world);
            auto params=load_sim_params("assets/physics/ride.json");
            auto& marker=traffic.actors().at(traffic.actors().front().responses->objects.front().id);
            auto p=traffic_position(marker,begin+9).value();
            Vec3 from{p.point.x-1.5*p.forward.x,0,p.point.z-1.5*p.forward.z};
            relocate_rider(rider,traffic_ground(world,from).point,std::atan2(p.forward.z,p.forward.x),params);
            for (double time:{begin+9,begin+site.preset.duration+1,begin+45}) {
                traffic.sync_events(time,1);
                traffic.step_objects(rider,from.x,from.z,time,world,params,false);
                auto pose=traffic_position(marker,time);
                expect(pose && pose->opacity==1 && !pose->entering,"authored marker expired beside rider");
            }
            rider.speed=6;
            traffic.step_objects(rider,p.point.x,p.point.z,begin+45+params.clock.physics_step,world,params,true);
            expect(rider.traffic.objects.strikes>0 && rider.traffic.objects.find(marker.index),"retained player marker");
            rider.position.x+=1000;
            traffic.step_objects(rider,rider.position.x,rider.position.z,begin+46,world,params,false);
            expect(!traffic_position(marker,begin+46) && rider.traffic.objects.slots.empty(),"authored site release");
        }
        traffic.reset("off",{},false);
        expect(traffic.site_events().empty() && traffic.commute_band(0)==-1,"retained disabled events");
        {
            // Repeat an approach on each imported two-way road. The control
            // has the same cruise traffic, with the rider on a different level.
            traffic.reset("standard",{},false,0,"course",3,320,3,"day",0,720);
            auto control=traffic;
            control.fork_contacts();
            const auto& car=traffic.actors().front();
            expect(car.motion && !car.schedule && car.role==TrafficActor::None,"missing local driver");
            const double d=car.path->length*(car.direction>0?.25:.75);
            const double distance=car.path->length+car.reentry+car.direction*(d-car.start);
            const int tick=int(std::ceil(120*distance/car.speed));
            auto lead=traffic_position(car,tick/120.+10/car.speed).value();
            auto slow=make_cyclist(world);
            slow.heading=std::atan2(car.direction*lead.forward.z,car.direction*lead.forward.x);
            slow.speed=1.;
            auto above=slow;
            double gap=INFINITY;
            for (int k=0;k<=360;++k) {
                const double time=(tick+k)/120.;
                double x=lead.point.x+std::cos(slow.heading)*k/120.;
                double z=lead.point.z+std::sin(slow.heading)*k/120.;
                slow.position={x,world.ride_elevation(x,z)+kRoadY,z};
                above.position={x,slow.position.y+5,z};
                traffic.advance_free(time,slow,world);
                control.advance_free(time,above,world);
                auto p=traffic_position(car,time).value().point;
                gap=std::min(gap,(x-p.x)*std::cos(slow.heading)+(z-p.z)*std::sin(slow.heading)-car.half_l-1.02);
            }
            const double time=tick/120.+3;
            const double delay=car.direction*(traffic_distance(control.actors().front(),time)-traffic_distance(car,time));
            std::cout<<"[follow] closest="<<gap<<" lag="<<delay<<"\n";
            expect(gap>0 && delay>1,"imported driver did not follow");
        }
        auto setup=[&] {traffic.reset("standard",{},false,0,"course",3,320,3);};
        setup();
        int cones=0,moving=0,reverse=0,barriers=0;
        auto& routes=doc.at("traffic").at("routes").as_array();
        const auto& work=doc.at("traffic").at("works").as_array().front();
        for(auto& a:traffic.actors()) {
            if (a.role==TrafficActor::Cone) {
                ++cones;
                if (a.barrier) {
                    ++barriers;
                    auto& track=a.responses->works.at(0);
                    expect(track.type(0)==(left?WorkType::Ballast:WorkType::Panel) &&
                        track.type(0)!=track.type(1),"first barrier and rotation");
                    expect(std::abs(a.at+15.2-a.path->length*work.at("fraction").as_number())<1e-5,"arc anchor");
                    auto p=traffic_position(a,9-a.start);
                    expect(p && p->opacity==1 && !p->entering,"active site");
                }
            }
            if (a.role!=TrafficActor::None) continue;
            expect((a.offset*a.direction<0)==left,"drive side");
            if (left && (a.kind=="bike" || a.kind=="car")) {
                expect(a.direction<0,"reverse-only");
                ++reverse;
            }
            for(int i=0;i<80;++i) {
                auto p=traffic_position(a,i),q=traffic_position(a,i+1);
                if (!p || !q || p->opacity<.9 || q->opacity<.9) continue;
                if (std::hypot(p->point.x-q->point.x,p->point.z-q->point.z)>1) {++moving;break;}
            }
        }
        std::cout<<"[fleet] moving="<<moving<<" reverse-only="<<reverse<<" cones="<<cones<<" barriers="<<barriers<<"\n";
        expect(moving && (!left || reverse) && cones==4 && barriers==1,"free traffic");
        auto race=[&]{traffic.reset_race(2,{},0,"check","forward:1:day:none",74013);};
        race();
        const auto recipe=traffic.race_record();
        expect(!recipe.empty() && !traffic.actors().empty(),"empty race");
        for(auto& a:traffic.actors()) expect(!a.barrier && a.role!=TrafficActor::Cone && a.role!=TrafficActor::Pilot,"race works");
        race();
        expect(traffic.race_record()==recipe && traffic.restore_race(recipe),"seed and restore");
        traffic.reset("standard",{},true,0,"course",3,321,3);
        for(auto& a:traffic.actors()) expect(a.role==TrafficActor::None,"isolated race works");

        MapLibrary guest(root/"guest");
        auto visit=guest.receive(map->canonical);
        auto dir=visit->directory;
        expect(visit->temporary && visit->desc.traffic && visit->hash==map->hash && !fs::exists(root/"guest/maps.json"),"guest");
        reject([&]{guest.install(visit);},"temporary install");
        reject([&]{guest.receive(map->canonical+" ");},"noncanonical");
        guest.publish(catalog,{},visit);
        expect(installed_map(world.campus(),map->revision)==visit && catalog.size()==8,"staging");
        guest.publish(catalog,visit);
        visit.reset();
        guest.publish(catalog);
        expect(!installed_map(world.campus(),map->revision) && !fs::exists(dir),"visitor disconnect");
        library.publish(catalog);
        auto changed=doc;
        auto cfg=changed.at("traffic");
        cfg.set("leftHand",J::make_bool(!left));
        changed.set("traffic",cfg);
        auto conflict=save(changed);
        reject([&]{library.install(conflict);},"same revision conflict");
        reject([&]{library.receive(conflict->canonical);},"different room content");
        changed.set("mapRevision",J::make_string("new"));
        auto next=save(changed);
        expect(library.install(next) && next->hash!=map->hash,"update");
        auto upgraded=*next->desc.traffic;
        expect(!upgraded.restore_race(recipe),"stale traffic plan");
        library.publish(catalog);
        expect(installed_map(world.campus(),map->revision)==map && installed_map(world.campus(),"new")==next,"revision lookup");
        if (!left) {
            // A real bounded timed recording through the same writer/reader as the client.
            CustomRoute route;
            route.id="check"; route.name="straight"; route.campus=world.campus(); route.map_revision=world.map_revision();
            for (double x:{0.,4.,8.}) route.gates.push_back(make_gate_from_pose({x,0,0},0));
            Playback pb;
            pb.bind(root.string(),world);
            TimeTrialSession trial;
            trial.set_save_root(root.string());trial.set_traffic_density(2);
            trial.start_route(route,BudgetClass::Open,"day",{},1);
            Rider rider;
            rider.speed=1;
            ActivitySession event;
            race();
            for(int i=0;i<=962 && trial.phase()!=TrialPhase::Finished;++i) {
                auto prev=rider.position;
                rider.position.x=i/120.;
                traffic.advance(i/120.,rider,world);
                trial.step(prev,rider,world,1000./120);
                pb.record(1./120,rider,i/120.,trial.elapsed_ms()*.001,trial,event,world,"classic",{},0,&traffic);
            }
            auto path=pb.share_path("timed");
            expect(read_playback(path).map_hash==map->hash,"replay identity");
            pb.bind(root.string(),world);
            expect(pb.open("timed") && pb.traffic() && pb.traffic()->race_record()==traffic.race_record(),"replay restore");
            pb.seek(.75);pb.seek(.1);pb.stop();
            auto wrong=[&](const LocalEntry& alt) {
                LocalMaps maps{alt};
                MapValidationScope scope(maps);
                MapWorldQuery other(alt->desc.world_path);
                Playback player;
                player.bind(root.string(),other);
                player.import_file(path,other);
                expect(!player.open("friend:0") && !player.open("timed"),"stale replay");
            };
            wrong(next);wrong(conflict);
            std::cout<<"[PASS] replay write/load/seek, old revision and same-ID hash mismatch\n";
            auto temp=root/"conversion";
            fs::create_directory(temp);
            auto converted=compile_map(map->canonical,temp,MapOutput::World);
            reject([&]{compile_map(map->source,temp,MapOutput::Mesh,next->hash);},"stale lazy mesh");
            expect(!fs::exists(temp/"scene.fzmesh"),"stale mesh published");
            auto bad=[&](auto change,const char* name) {
                auto details=converted.details;
                auto data=details.at("traffic");
                change(data);
                details.set("traffic",std::move(data));
                reject([&]{import_map_traffic(doc,doc,map->hash,details,world);},name);
            };
            bad([](J& v){v.set("schema",J::make_number(2));},"details schema");
            bad([](J& v){v.set("model",J::make_number(12));},"model injection");
            bad([](J& v){auto p=v.at("paths");auto r=p.arr_val[0].at("rows");r.arr_val[4]=J::make_number(0);
                p.arr_val[0].set("rows",r);v.set("paths",p);},"arc");
            bad([](J& v){auto p=v.at("paths");auto r=p.arr_val[0].at("rows");r.arr_val[2]=J::make_number(7);
                p.arr_val[0].set("rows",r);v.set("paths",p);},"elevation");
            bad([](J& v){auto r=v.at("routes");r.arr_val[0].set("path",J::make_number(99));v.set("routes",r);},"path");
            bad([](J& v){auto r=v.at("works");r.arr_val[0].set("initialBarrierTypeId",J::make_number(2));v.set("works",r);},"preset");
            auto invalid=doc;
            invalid.set("schemaVersion",J::make_number(2));
            reject([&]{save(invalid);},"v2 declaration");
            invalid.set("schemaVersion",J::make_number(4));
            reject([&]{save(invalid);},"future version");
            auto bridge=parse_json_file((fixtures/"cycle-crossing.json").string());
            bridge.set("schemaVersion",J::make_number(3));
            auto routeList=doc.at("traffic").at("routes");
            routeList.arr_val[0].set("road",J::make_string("underpass"));
            cfg.set("routes",routeList);cfg.set("works",J::make_array());
            bridge.set("traffic",cfg);
            reject([&]{save(bridge);},"bridge layers");
            auto plain=doc;
            auto roadsOnly=doc.at("traffic");
            roadsOnly.set("works",J::make_array());
            plain.set("traffic",roadsOnly);
            auto roads=save(plain);
            expect(bool(roads->desc.traffic),"routes lost without works");
            auto noSites=*roads->desc.traffic;
            noSites.reset("standard",{},false,0,"course",3,320,3,"day",0,720);
            expect(!noSites.actors().empty() && noSites.site_events().empty(),"implicit construction site");
            for (const auto& actor:noSites.actors())
                expect(!actor.barrier && actor.role!=TrafficActor::Cone,"implicit work object");
            std::erase_if(plain.obj_val,[](auto& p){return p.first=="traffic";});
            expect(!save(plain)->desc.traffic,"undeclared v3");
            auto old=library.prepare(fixtures/"harbor.json");
            expect(!old->desc.traffic,"legacy");
            auto desc=map->desc;
            desc.preview_crc=world.crc32()^1;
            reject([&]{load_map_bundle(desc,{});},"cache crc");
        }
        MapLibrary reopened(root);
        reopened.load(true);
        expect(reopened.maps().size()==2,"reopen count");
        auto restored=resolve_local_map(reopened.maps().front());
        expect(restored->hash==map->hash && restored->desc.traffic && !fs::exists(restored->desc.mesh_path),"deferred scene");
        auto loaded=load_map_bundle(restored->desc,{});
        auto retry=ride_traffic(restored->desc,*loaded->world,true);
        expect(retry.restore_race(recipe) && retry.race_record()==recipe,"deferred retry");
        library.erase(next);library.erase(map);
        library.publish(catalog,map);
        expect(bool(installed_map(world.campus(),map->revision)),"delete while riding");
        library.publish(catalog);
        expect(!installed_map(world.campus(),map->revision),"unmount");
        std::cout<<"[PASS] "<<routes.size()<<" routes, update, guest, delayed restart, remove\n";
    }
}
} // namespace forzero
