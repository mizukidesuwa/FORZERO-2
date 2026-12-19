#include "core/json.hpp"
#include "render/hud_overlay.hpp"
#include "world/city_map.hpp"

#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace forzero;
std::string context;
int samples=0, trips=0;
double peak=0;
void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(context + " " + message);
}

void compare(std::optional<BusPose> pose, const JsonValue& row, int offset=0) {
    check(pose.has_value(), "missing pose");
    const auto& r=row.as_array();
    double error=std::max({std::abs(pose->position.x-r.at(offset).as_number()),
        std::abs(pose->position.y-r.at(offset+1).as_number()),
        std::abs(pose->position.z-r.at(offset+2).as_number()),
        std::abs(wrap_angle(pose->heading-r.at(offset+3).as_number()))});
    peak=std::max(peak,error);
    if (!(error<1e-8)) {
        std::cerr << "First divergence at sample " << samples << " error " << error
                  << " actual " << pose->position.x << ' ' << pose->position.y << ' ' << pose->position.z
                  << ' ' << pose->heading << " expected " << to_json_string(row) << '\n';
        check(false,"pose mismatch");
    }
    ++samples;
}

void test_bus(MapWorldQuery& world, BusRide& b) {
    const auto& id=world.campus();
    b.reset(world);
    if (id!="whut" && id!="yuehai") {
        check(!b.active() && !b.choosing() && !b.vehicle() && b.stops().empty(), "old network retained");
        return;
    }
    const auto ref=parse_json_file("build/city-map/"+id+".json");
    check(ref.as_array().size()==(id=="whut"?12:42), "trip count");
    for (const auto& trip:ref.as_array()) {
        const int start=trip.at("start").as_int(), end=trip.at("end").as_int();
        const auto p=b.stops().at(start).position;
        const double wait=trip.at("wait").as_number();
        context=id+" "+std::to_string(start)+"->"+std::to_string(end);
        auto start_trip=[&] {
            check(b.nearby(p)==start && b.command(BusRide::Action,p) && b.choosing(), "start");
            check(!b.command(BusRide::Select+start,p), "same stop");
            check(b.command(BusRide::Select+end,p) && b.active(), "choose");
            if (wait) {
                check(b.waiting() && !b.onboard() && !b.command(BusRide::Action,p), "early boarding");
                const auto& refs=trip.at("approach").as_array();
                for(size_t i=0;i<refs.size();++i) {
                    if (i) b.tick(wait/4);
                    compare(b.vehicle(),refs[i]);
                }
                check(b.command(BusRide::Action,p),"board");
            }
            check(b.onboard(),"not aboard");
        };
        start_trip();
        double last=0;
        for (const auto& sample : trip.at("samples").as_array()) {
            double t=sample.as_array()[0].as_number();
            b.tick(t-last);
            last=t;
            if (&sample==&trip.at("samples").as_array().back()) {
                if (b.active()) b.tick(1e-10);
                check(!b.active() && !b.vehicle(), "arrival");
                compare(b.take_pose(),trip.at("drop"));
            } else {
                compare(b.take_pose(),sample,1);
                compare(b.vehicle(),sample,1);
                check(!b.hint().empty(),"missing live hint");
            }
        }
        start_trip();
        check(b.command(BusRide::Action,p) && !b.active(), "skip");
        compare(b.take_pose(),trip.at("drop"));
        for (const auto& stop:trip.at("stops").as_array()) {
            start_trip();
            b.tick(stop.as_array().front().as_number());
            check(b.primary()=="下车" && b.command(BusRide::Action,p), "intermediate alighting");
            compare(b.take_pose(),stop,1);
        }
        start_trip();
        check(b.command(BusRide::Cancel,p) && !b.active() && !b.vehicle(), "cancel");
        auto pose=b.take_pose();
        check(pose && b.nearby(pose->position)==start,"cancellation drop");
        ++trips;
    }
}

void test_map(MapWorldQuery& world, int& landmarks, int& venues, int& stations, int& roads) {
    CityMap map;
    map.open(world,{});
    check(!map.labels.empty() && !map.roads.empty(),"no labels or roads");
    std::set<std::string_view> names;
    for (const auto& l : map.labels) {
        check(!l.name.empty() && std::isfinite(l.x) && std::isfinite(l.z),"invalid label");
        if (l.kind <= CityLabel::Landmark) {
            map.selected = int(&l - map.labels.data());
            check(map.can_route(),"missing entrance");
            map.command(CityMap::Navigate);
            check(map.destination && map.destination_name == l.name,"destination");
            auto p = *map.destination;
            check(std::abs(p.y-world.ride_elevation(p.x,p.z)-kRoadY)<1e-6 || l.kind==CityLabel::Landmark,
                  "entrance elevation");
            check(map.arrived(p,1.15) && !map.arrived(p,1.16),"stop speed");
            p.x += l.radius+.001;
            check(!map.arrived(p,0),"outside radius");
            map.command(CityMap::Navigate);
            check(!map.destination && map.destination_name.empty(),"cancel destination");
        }
        if (l.kind==CityLabel::Venue) ++venues;
        if (l.kind==CityLabel::Station) ++stations;
        if (l.kind==CityLabel::Landmark) ++landmarks;
        if (l.kind==CityLabel::Road) names.insert(l.name);
    }
    roads+=int(names.size());
    auto view=map.canvas_view(1280,720);
    auto pivot=view.pixel(map.center);
    pivot.x+=11;
    auto anchor=map.center;
    anchor.x+=11/view.scale;
    map.move_view(view,pivot,pivot,2);
    check(std::abs(map.canvas_view(1280,720).pixel(anchor).x-pivot.x)<.001f,"zoom pivot");
    for (int i=0;i<9;++i) map.command(CityMap::ZoomIn);
    check(map.zoom==12,"zoom cap");
    map.command(CityMap::Overview);
    check(map.zoom==1 && map.selected==-1,"overview");
    map.command(CityMap::Next);
    check(map.selected>=0 && map.zoom==4,"cycle");
    map.command(CityMap::Navigate);
    const auto selected=map.selected;
    map.open(world,{});
    check(map.destination && map.selected==selected,"resume navigation");
    map.clear_destination();
    map.command(CityMap::Focus);
    view=map.canvas_view(1280,720);
    map.tap(view,view.mid(),12,100);
    check(map.selected>=0,"tap");
    map.tap(view,view.mid(),12,200);
    check(map.zoom==8,"double tap");
    for(int i=0;i<6;++i) {
        map.command(CityMap::Filter);
        map.command(CityMap::Next);
        check(map.selected>=0 && map.visible(map.labels[map.selected]),"category");
    }
    map.open(world,{});
    HudState h;
    h.world=&world;
    h.map_label=world.campus();
    map.command(CityMap::Next);
    for (auto size : {std::pair{390,844},std::pair{1600,900},std::pair{844,390}}) {
        h.touch_ui=size.first<900;
        for (bool big : {false,true}) {
            h.city_map=big ? &map : nullptr;
            h.can_navigate = true;
            std::vector<UiButton> buttons;
            auto mesh=build_game_hud(h,size.first,size.second,&buttons);
            check(!mesh.empty(),"empty map HUD");
            for (auto& v:mesh) check(std::isfinite(v.x) && std::isfinite(v.y),"invalid HUD vertex");
            check(std::any_of(buttons.begin(),buttons.end(),[&](const auto& button){
                return button.action==(big?UiAction::CityMapCommand:UiAction::CityMapOpen);
            }),"missing map control");
            if (big) for (auto& button:buttons)
                check(button.x>=0 && button.y>=0 && button.x+button.w<=1.001 && button.y+button.h<=1.001,
                      "map control outside viewport");
            if (big) {
                auto nav=[](const auto& b) { return b.action==UiAction::CityMapCommand && b.index==CityMap::Navigate; };
                check(std::any_of(buttons.begin(),buttons.end(),nav),"missing navigation control");
                h.can_navigate=false;
                buttons.clear();
                build_game_hud(h,size.first,size.second,&buttons);
                check(std::none_of(buttons.begin(),buttons.end(),nav),"event navigation leaked");
            }
        }
    }
}
} // namespace

int main() try {
    int landmarks=0,venues=0,stations=0,roads=0;
    BusRide bus;
    for (std::string id : {"whut","yuehai","bloomsbury","shunde","shunde2","gdut","zzu","tai-tam-tuk"}) {
        context=id;
        MapWorldQuery world("assets/maps/"+id+"/world.fzwq");
        test_map(world,landmarks,venues,stations,roads);
        test_bus(world,bus);
    }
    check(landmarks==101 && venues==50 && stations==24 && roads==766,"label coverage");
    check(trips==54,"trip coverage");
    std::cout<<"8 maps, 3 viewport sizes, "<<landmarks<<" landmarks, "<<venues<<" venues, "<<stations
             <<" stations, "<<roads<<" road names, "<<trips<<" trips, "<<samples<<" pose checks, max error "<<peak<<'\n';
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
