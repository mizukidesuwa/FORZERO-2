#pragma once
#include "race/tuning_io.hpp"
#include "app/race_prep.hpp"
#include "app/exploration_map.hpp"
#include "app/ride_links.hpp"
#include "race/activities.hpp"
#include "race/rivals.hpp"
#include "render/gpu_renderer.hpp"
#include "world/city_map.hpp"

namespace forzero {
struct RideEvents {
    ActivityProgress progress;
    ActivitySession session, navigation;
    RivalRace pack;
    BusRide bus;
    CityMap city;
    ExplorationMap survey;
    SectionGuide road;
    RideLinks links;
    struct MapPreview {
        RideLinks::Kind kind;
        std::string route;
        bool reverse;
        int laps,cursor,tab,site;
    };
    std::optional<MapPreview> from_map;
    bool explore_from_map=false;
    bool panel = false, map_open = false, strong = false;
    int pack_difficulty = 0;
    // Workshop references require a route solve. Reuse it until this choice
    // changes. Re-evaluate the personal time independently of the geometry.
    struct TeamPreview {
        std::string campus,revision,id,code;
        int laps=1;
        bool reverse=false;
        VehicleId vehicle=VehicleId::Bike;
        std::optional<double> gold;
        RivalPace pace;
        bool matches(const CustomRoute& r,VehicleId v) const {
            return r.id==id && r.campus==campus && r.map_revision==revision && r.route_code==code &&
                r.laps==laps && r.reversed==reverse && v==vehicle;
        }
    };
    std::optional<TeamPreview> pack_preview;
    void preview_team(const RacePrep& prep,MapWorldQuery& world,VehicleId vehicle,int level,
                      const std::vector<RouteLibraryEntry>& entries,int cursor) {
        if (!panel || tab!=0 || level!=3 || cursor<0 || cursor>=int(entries.size())) {
            pack_preview.reset();
            return;
        }
        const auto& entry=entries[cursor];
        const auto& r=entry.route;
        if (!pack_preview || !pack_preview->matches(r,vehicle)) {
            pack_preview=TeamPreview{r.campus,r.map_revision,r.id,r.route_code,r.laps,r.reversed,vehicle,{},{}};
            if (const auto* c=prep.official(r);c && r.package_distances.empty())
                pack_preview->gold=c->targets(vehicle).gold_ms;
            else if (!r.package_distances.empty() || r.waypoints.size()>=2)
                pack_preview->gold=workshop_gold_ms(r,world,vehicle);
        }
        if (pack_preview->gold) pack_preview->pace=rival_pace(*pack_preview->gold,level,entry.pb_ms.value_or(0));
    }
    int tab = 0, site = 0;
    ActivitySaveSession progress_file;
    int discoveries = 0;
    bool discoveries_pending = false;
    bool busy() const { return session.active() || bus.active(); }
    bool overlay() const { return panel || map_open || bus.choosing(); }
    bool ended() const { return session.active() && !session.running(); }
    void leave() {
        pack.clear();
        session.stop();
        panel = map_open = false;
        links={};
        from_map.reset();
    }

    static std::string win_id(const CustomRoute& r, VehicleId v, int level) {
        return destination(r.campus,r.map_revision)+":"+r.id+(r.reversed?":r:":":f:")+std::to_string(r.laps)+(v==VehicleId::Bike?":bike:":":trail:")+std::to_string(level);
    }
    static const WorkshopNetwork* network(const RacePrep& prep) {
        return prep.editor ? &prep.editor->network : nullptr;
    }
    // The map pauses local delivery. Calculate up to three estimates once
    // on opening it and keep previews independent of the live guide.
    void list_orders(MapWorldQuery& world, const WorkshopNetwork* graph, const Rider& rider) {
        links={};
        links.title="先送哪一单";
        ActivitySession preview;
        for (auto* site:session.orders()) {
            const Vec3 goal{site->x,site->y,site->z};
            preview.guide_to(rider,world,graph,goal);
            const auto& guide=preview.guide();
            const auto direct=std::hypot(goal.x-rider.position.x,goal.z-rider.position.z);
            std::string note="直线 "+std::to_string(std::lround(direct))+" 米";
            if(!guide.line.empty())
                note="沿路约 "+std::to_string(std::lround(guide.distance))+" 米    "+note;
            if(site==session.target()) links.cursor=links.size();
            links.rows.push_back({RideLinks::Priority,links.size(),std::string(site->name),std::move(note)});
        }
    }
    bool at_selected_stop(const MapWorldQuery& world, Vec3 pos) const {
        const auto stops=roadside_landmarks(world.campus(),world.map_revision());
        return site>0 && site<=int(stops.size()) && at_courier_stop(pos,stops[site-1]);
    }
    int next_stop(std::span<const RoadsideLandmark> stops, Vec3 pos) const {
        const int n=int(stops.size());
        for(int offset=0;offset<n;++offset) {
            const int i=(site+offset)%n;
            if(!at_courier_stop(pos,stops[i])) return i+1;
        }
        return 0;
    }
    void choose_next_stop(const MapWorldQuery& world, Vec3 pos) {
        session.stop();
        panel=true;
        tab=2;
        if(const int next=next_stop(roadside_landmarks(world.campus(),world.map_revision()),pos)) site=next;
    }
    void cycle(const std::vector<RouteLibraryEntry>& entries, int& cursor, int step, const MapWorldQuery& world) {
        if (tab==2) {
            const int n=int(roadside_landmarks(world.campus(),world.map_revision()).size())+1;
            site=(site+step+n)%n;
        } else {
            const int n=int(entries.size());
            if(n) cursor=(cursor+n+step)%n;
        }
    }
    void decorate(HudState& s, const MapWorldQuery& world, const Rider& player,
                  const PlayerProfile& profile, const TimeTrialSession& trial,
                  const std::vector<RouteLibraryEntry>& entries, int cursor) const {
        if (map_open) s.events.city_map=&city;
        s.events.can_navigate=trial.phase()==TrialPhase::FreeRide && s.practice.phase==PracticePhase::Off && !busy();
        if (s.events.can_navigate && city.destination) {
            s.events.marker=city.destination;
            s.events.destination_name=city.destination_name;
            s.events.navigation=&navigation.guide();
            if (city.guiding_stop() && s.events.navigation->distance<=20 &&
                s.events.navigation->line.size()==2) {
                s.events.guide_status="靠边停稳";
                if (s.events.navigation->distance<=city.destination_radius) s.events.guide_hint="请停车";
            }
            if(city.entry_target && road.index>=0) {
                if(!road.path.line.empty()) s.events.navigation=&road.path;
                if(!road.status.empty()) s.events.destination_name=road.arrows.name;
                s.events.guide_status=road.status;
                s.events.guide_hint=road.hint;
            }
            s.events.guide_path=&s.events.navigation->line;
        }
        if (trial.phase()==TrialPhase::FreeRide && s.practice.phase==PracticePhase::Off && !session.active())
            s.events.bus=&bus;
        s.events.panel_open=panel;
        s.events.tab=tab;
        s.events.progress=&progress;
        s.events.strong=strong;
        s.events.team_size=profile.team_size;
        s.events.difficulty=profile.team_difficulty;
        const auto wins=[&](const CustomRoute& route, int level) {
            auto it=profile.team_wins.find(win_id(route,player.vehicle,level));
            if (it!=profile.team_wins.end()) s.events.team_wins=it->second;
        };
        if (panel) {
            if (tab==2) {
                s.events.title="连续接单";
                const auto stops=roadside_landmarks(world.campus(),world.map_revision());
                s.events.note=stops.empty()?"本图没有送达点":stops.size()==1?"本站送达后，离站再接":
                              stops.size()==2?"最多同时接两单，沿途补单":"最多同时接三单，沿途补单";
                if(stops.empty()) s.events.unavailable="本图暂无可送达的地点";
                else if(!next_stop(stops,player.position)) s.events.unavailable="请先骑出送达范围再接单";
                if (site>0 && site<=int(stops.size())) {
                    const auto& p=stops[site-1];
                    s.events.title=p.name;
                    if(at_courier_stop(player.position,p)) {
                        s.events.note="你已在本站";
                        s.events.choose_next_stop=s.events.unavailable.empty();
                    } else {
                        s.events.note="指定地点，直线距离 "+std::to_string(int(std::hypot(p.x-player.position.x,p.z-player.position.z)))+" 米";
                    }
                }
            } else if (cursor>=0 && cursor<int(entries.size())) {
                const auto& route=entries[cursor].route;
                s.events.title=route.name;
                s.events.note=std::string(player.vehicle==VehicleId::Bike?"自行车":"摩托车")+
                    (route.reversed?"    反向":"    正向")+"    "+std::to_string(route.laps)+" 圈";
                wins(route,profile.team_difficulty);
                if (!tab && pack_preview && pack_preview->gold) {
                    s.events.pace_ms=pack_preview->pace.ms;
                    s.events.pace_personal=pack_preview->pace.from_personal;
                    s.events.pace_has_record=entries[cursor].pb_ms.value_or(0)>0;
                }
                if(tab==3 && !route.starts_before_gate) s.events.unavailable="此路线没有起跑门，请另选固定或工坊路线";
                else if(tab<2 && !route.official && route.waypoints.size()<2)
                    s.events.unavailable="此路线缺少配速轨迹，请另选固定或工坊路线";
            } else s.events.unavailable="本图没有可用路线";
        }
        if (!panel && trial.team() && !pack.poses().empty()) {
            s.events.team=true;
            s.events.team_size=int(pack.poses().size());
            if (trial.phase()==TrialPhase::Finished) s.events.gate_ranks=pack.gate_ranks();
            s.events.team_rank=pack.rank(player,trial.next_gate(),trial.phase()==TrialPhase::Finished,trial.elapsed_ms());
            s.events.wake=player.draft_charge;
            s.events.burst=player.draft_burst;
            s.events.team_unranked=summarize_build(trial.active_vehicle(),trial.active_parts(),trial.active_budget(),trial.active_tuning()).illegal;
            wins(trial.active_route(),pack_difficulty);
            for (auto& peer:pack.poses()) if (!peer.finished_ms) s.events.peer_points.push_back(peer.position);
        }
        if (session.active()) {
            s.events.active=&session;
            if (session.chase()) {
                if (const auto ping=session.ping()) s.events.marker=ping->position;
            } else if (auto target=session.target()) {
                s.events.marker=Vec3{target->x,target->y,target->z};
                s.events.guide_path=&session.guide().line;
                for (auto* stop:session.orders()) if (stop!=target) s.events.peer_points.push_back({stop->x,stop->y,stop->z});
            }
        }
    }
    StreetActors actors(const Rider& rider, WakePair& wake, double clock,
                        const std::vector<RivalPose>& peers={}, bool playback=false) const {
        StreetActors result;
        result.hide_player=!playback && bus.onboard();
        auto add=[&](const RivalPose& pose, const BikePaint* paint, gpu::MotionKey identity) {
            // The room also applies the shorter visibility radius for each role.
            const double range=pose.seat>=0?85.:65.;
            const double separation=std::hypot(pose.position.x-rider.position.x,pose.position.z-rider.position.z);
            if (separation>range) return;
            // A district round shares a single start. Keep both recorded tracks
            // and the original catch distance, but don't draw two riders in one
            // place while the runner and hunter are still stationary.
            if (separation<.2 && std::abs(pose.position.y-rider.position.y)<.2 &&
                std::abs(pose.speed)<.01 && std::abs(rider.speed)<.01 &&
                std::cos(pose.heading-rider.heading)>.999) return;
            auto& p=result.riders.emplace_back();
            static_cast<GhostPose&>(p)=pose;
            p.skin=pose.skin;
            p.identity=identity;
            const double shake=pose.contact_shake*std::sin(clock*42)*(pose.vehicle==VehicleId::Bike?.16:.14);
            if (!playback && pose.seat<0) {
                // AI opponents supply a path, not a measured body pose.
                p.motion.lean+=shake;
            }
            if (paint) {
                p.paint[0]=paint->r; p.paint[1]=paint->g; p.paint[2]=paint->b;
            }
        };
        if (!playback) for (auto& p:pack.poses()) if (!p.finished_ms) {
            auto paint=find_bike_paint(p.paint);
            add(p,&paint,{0,std::uint32_t(&p-pack.poses().data()),RivalRider,0});
        }
        for (auto& p:peers) {
            auto paint=find_bike_paint(p.paint);
            const auto seat=p.seat<0?0u:std::uint32_t(p.seat);
            add(p,&paint,{p.display_track,seat,playback?RecordedRider:NetworkRider,0});
        }
        if (!playback && pack.draft().leader>=0) {
            const auto p=rider.position;
            wake={{p.x+.63*std::cos(rider.heading),p.y+.47,p.z+.63*std::sin(rider.heading)},pack.draft().rear,true};
        }
        return result;
    }
};
} // namespace forzero
