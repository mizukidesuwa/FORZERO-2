#include "app/race_prep.hpp"
#include "app/ride_links.hpp"
#include "race/profile_archive.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace forzero;
namespace fs=std::filesystem;
namespace {
void check(bool ok,const std::string& why) { if (!ok) throw std::runtime_error(why); }

void ride(Exploration& map,ActivityProgress& p,std::size_t index=0,MapWorldQuery* below=nullptr) {
    const auto& sections=map.sections();
    check(map.status()==segments::Status::Ready && !sections.empty(),"no reachable sections");
    const auto& s=sections.at(index);
    auto trace=[&](bool reverse,bool reset,double height,bool under=false) {
        std::vector<Vec3> points;
        auto offset=[](const RouteGate& g,double d) {
            return Vec3{g.pos.x+d*g.forward.x,g.pos.y,g.pos.z+d*g.forward.z};
        };
        points.push_back(offset(s.gates.front(),-.5));
        for (const auto& g:s.gates) points.push_back(g.pos);
        points.push_back(offset(s.gates.back(),.5));
        if (reverse) std::reverse(points.begin(),points.end());
        map.reset();
        std::uint64_t tick=0;
        int added=0;
        int exits=0,visits=0;
        const bool was_known=map.discovered(p,s);
        const int before=map.found(p);
        for (std::size_t i=1;i<points.size();++i) {
            if (reset && i==points.size()/2) map.reset();
            const Vec3 a=points[i-1],b=points[i];
            auto at=[&](double t) {
                Vec3 q{mix(a.x,b.x,t),height+mix(a.y,b.y,t),mix(a.z,b.z,t)};
                if(under) q.y=below->ride_elevation(q.x,q.z)+kRoadY;
                return q;
            };
            for (int j=0;j<80;++j) {
                auto hit=map.step(at(j/80.),at((j+1)/80.),tick++,p,&s);
                check((hit.last!=nullptr)==(hit.added>0),"discovery notice mismatch");
                exits+=hit.next==s.gates.size();
                visits+=hit.first_visit;
                check(!hit.first_visit || hit.next==s.gates.size(),"premature exit");
                added+=hit.added;
            }
        }
        check(added==map.found(p)-before,"incorrect discovery count");
        const bool through=!reverse && !reset && !under && height==0;
        check(exits==int(through) && visits==int(through && !was_known),"guided traversal and discovery disagree");
    };
    const auto initial=p;
    trace(false,true,0);
    trace(false,false,6);
    check(p==initial,"reset or upper deck counted");
    auto seen=[&] {
        for (const auto& [key,items]:p.discovered)
            if (key.starts_with("@explore:1:roads:") && items.contains(s.id)) return true;
        return false;
    };
    trace(true,false,0);
    check(!seen(),"reverse credited the forward edge");
    if(below) {
        trace(false,false,0,true);
        check(!seen(),"ground ride credited the bridge above");
    }
    trace(false,false,0);
    check(seen(),"forward not credited");
    const auto recorded=p;
    trace(false,false,0);
    check(p==recorded,"duplicate discovery");
}

void off_road(Exploration& map,MapWorldQuery& world) {
    const auto& sections=map.sections();
    const auto section=std::find_if(sections.begin(),sections.end(),[](const auto& s){return s.id=="e0/1";});
    check(section!=sections.end() && section->gates.size()>3,"missing road departure fixture");
    const auto& gates=section->gates;
    const auto& a=gates[1].pos;
    const auto& b=gates[2].pos;
    const double dx=b.x-a.x,dz=b.z-a.z,length=std::hypot(dx,dz);
    const auto along=[&](const RouteGate& g,double offset) {
        return Vec3{g.pos.x+offset*g.forward.x,g.pos.y,g.pos.z+offset*g.forward.z};
    };
    auto trace=[&](double side,double rise) {
        CityMap city;
        SectionGuide guide;
        guide.start(city,int(section-sections.begin()),*section,world);
        check(guide.target(city,map)==&*section,"missing road target");
        const auto wrong=along(gates.front(),1);
        check(guide.update(city,*section,wrong,0) && !guide.riding &&
              guide.path.line.size()==3 && !guide.hint.empty(),"opposite side of entrance");
        auto above=wrong;
        above.y+=5;
        check(!guide.update(city,*section,above,0) && guide.path.line.empty(),"guidance on different deck");
        check(guide.update(city,*section,gates.front().pos,0) && !guide.riding &&
              !guide.hint.empty() && city.destination,"stopping at gate cleared target");
        std::vector<Vec3> points{along(gates.front(),-.5)};
        for (std::size_t j=0;j<gates.size();++j) {
            points.push_back(gates[j].pos);
            if (j==1) for(double t:{.22,.78})
                points.push_back({a.x+t*dx+side*dz/length,a.y+rise,a.z+t*dz-side*dx/length});
        }
        points.push_back(along(gates.back(),.5));
        ActivityProgress progress;
        map.reset();
        double grass=0;
        std::uint64_t tick=0;
        auto prev=points.front();
        bool entered=false,finished=false;
        for (std::size_t j=1;j<points.size();++j) {
            const auto u=points[j-1],v=points[j];
            for (int k=1;k<=100;++k) {
                const double t=k/100.;
                const Vec3 q{mix(u.x,v.x,t),mix(u.y,v.y,t),mix(u.z,v.z,t)};
                if (world.surface_kind_at(q.x,q.z,true,false)=="grass")
                    grass+=std::hypot(q.x-prev.x,q.z-prev.z);
                const auto hit=map.step(prev,q,tick++,progress,&*section);
                if(hit.next==gates.size()) {
                    finished=true;
                    city.clear_destination();
                } else if(!finished) {
                    guide.update(city,*section,q,hit.next);
                    if(guide.riding) {
                        entered=true;
                        check(city.destination->x==gates.back().pos.x && city.destination->z==gates.back().pos.z &&
                              guide.path.line.size()==gates.size()-hit.next+1,"guided exit or remaining road");
                    }
                }
                prev=q;
            }
        }
        if (side==7) check(grass>6,"fixture did not leave the road");
        check(entered && (finished ? !guide.target(city,map) :
              (guide.retry && !guide.riding && city.destination->x==gates.front().pos.x &&
               city.destination->z==gates.front().pos.z)),"interrupted guide did not return to the entrance");
        city.clear_destination();
        check(!guide.target(city,map),"cancelled road still active");
        for (const auto& [_,ids]:progress.discovered) if (ids.contains(section->id)) return true;
        return false;
    };
    check(!trace(7,0) && !trace(0,3) && trace(2,0),"span departure, layer change or valid offset");
    CustomRoute preview;
    preview.campus=world.campus();
    preview.map_revision=world.map_revision();
    preview.preview.push_back(along(gates.front(),-.5));
    for(const auto& g:gates) preview.preview.push_back(g.pos);
    preview.preview.push_back(along(gates.back(),.5));
    check(Exploration::follows(world,preview,*section),"no preview for a shared road");
    auto other=*section;
    for(auto& g:other.gates) g.pos.y+=5;
    check(!Exploration::follows(world,preview,other),"associated distant deck");
    std::reverse(preview.preview.begin(),preview.preview.end());
    check(!Exploration::follows(world,preview,*section),"associated opposite direction");
    std::reverse(preview.preview.begin(),preview.preview.end());
    preview.preview.insert(preview.preview.begin()+3,{(a.x+b.x)/2+dz*9/length,a.y,(a.z+b.z)/2-dx*9/length});
    check(!Exploration::follows(world,preview,*section),"associated route detouring between stations");
}

void recommendations(MapWorldQuery& world,const RacePrep& prep,const ActivityProgress& progress,bool scan) {
    const auto& data=prep.exploration;
    const auto graph=prep.exploration_network.get();
    CityMap city;
    city.open(world,{});
    ExplorationMap survey;
    Rider rider;
    const auto& sections=data.sections();
    const int n=int(sections.size());
    int changed=0,comparable=0,outside=0,samples=0;
    double largest=0,elapsed=0,peak=0;
    std::string example;
    for (int i=0;i<std::max(1,n);i+=scan?1:std::max(1,n/5)) {
        if (n) {
            const auto& gates=sections[i].gates;
            rider.position=gates[gates.size()/2].pos;
        }
        const auto t=std::chrono::steady_clock::now();
        survey.open(city,data,progress,rider,world,graph);
        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
        elapsed+=ms;
        peak=std::max(peak,ms);
        ++samples;
        std::vector<int> candidates;
        for (int j=0;j<n;++j) {
            const auto& row=survey.items[j];
            if (row.discovered || int(candidates.size())>=ExplorationMap::candidate_limit) {
                check(!row.road_distance,"planned beyond nearby budget");
                continue;
            }
            candidates.push_back(j);
            ActivitySession actual;
            const auto goal=sections[row.index].gates.front().pos;
            actual.guide_to(rider,world,graph,goal);
            const auto& guide=actual.guide();
            check(guide.line.empty()?!row.road_distance:
                row.road_distance && std::abs(*row.road_distance-guide.distance)<.001,"preview differs from guide");
        }
        if (candidates.empty()) {
            check(survey.filter==ExplorationMap::All && survey.nearby.empty() && !survey.by_road,"stale recommendations");
            survey.close(city);
            continue;
        }
        check(survey.filter==ExplorationMap::Nearby && survey.matches.size()==std::min(size_t(3),candidates.size()),
              "nearby count");
        const auto dist=[&](int j){return survey.items[j].road_distance;};
        const bool complete=std::all_of(candidates.begin(),candidates.end(),[&](int j){return bool(dist(j));});
        check(complete==survey.by_road,"mixed direct and routed ranking");
        if (complete) {
            ++comparable;
            const int original=candidates.front(),selected=survey.matches.front();
            const double saved=*dist(original)-*dist(selected);
            changed+=saved>1;
            outside+=std::find(candidates.begin(),candidates.begin()+survey.matches.size(),selected)==
                     candidates.begin()+survey.matches.size();
            if (saved>largest) {
                largest=saved;
                example=std::to_string(i)+" "+sections[survey.items[original].index].name+" "+
                    std::to_string(*dist(original))+" -> "+sections[survey.items[selected].index].name+
                    " "+std::to_string(*dist(selected));
            }
        }
        for (int id:survey.matches) {
            const auto first=std::min_element(candidates.begin(),candidates.end(),[&](int a,int b){
                return complete ? *dist(a)<*dist(b) : a<b;
            });
            check(*first==id,"wrong entrance ranking or direction");
            candidates.erase(first);
        }
        const auto before=survey.matches;
        if (!i) {
            const int selected=survey.choice();
            survey.close(city);
            survey.open(city,data,progress,rider,world,graph,sections[selected].id);
            check(survey.can_remember && survey.remembered==selected,"bookmark changed direction");
            survey.show(city,data,survey.remembered);
            check(survey.choice()==selected && !city.destination,"bookmark started navigation");
            survey.close(city);
            survey.open(city,data,progress,rider,world,graph,"nonexistent-section");
            check(survey.remembered<0,"guessed bookmark on a missing road");
        }
        survey.apply(city,data,ExplorationMap::All);
        for(int j=0;j<n;++j) check(survey.matches[j]==j,"changed all sections order");
        survey.apply(city,data,ExplorationMap::Nearby);
        check(before==survey.matches && !city.destination,"lost preview on filter or changed destination");
        survey.close(city);
    }
    std::cout<<"nearby "<<world.campus()<<" samples="<<samples<<" routed="<<comparable<<" saved>1m="<<changed
             <<" outside3="<<outside<<" max="<<largest<<" mean_ms="<<elapsed/samples<<" peak_ms="<<peak<<" "<<example<<'\n';
}

void place_links(MapWorldQuery& world,const RacePrep& prep,const ActivityProgress& progress) {
    CityMap city;
    city.open(world,{});
    ExplorationMap survey;
    RideLinks links;
    const auto& roads=prep.exploration;
    const auto sites=roadside_landmarks(world.campus(),world.map_revision());
    Rider vehicle;
    auto& rider=vehicle.position;
    auto update=[&](double speed=0) {
        vehicle.speed=speed;
        links.update(world,city,survey,roads,progress,prep.courses,vehicle,prep.exploration_network.get());
    };
    int outdoor=0,onward=0,entrances=0;
    for (int i=0;i<int(city.labels.size());++i) {
        const auto& lot=city.labels[i];
        if (!lot.has_stop()) continue;
        city.selected=i;
        city.command(CityMap::Navigate,&world);
        rider=lot.target(&world);
        check(city.arrived(world,rider,0),"expected an outdoor arrival");
        city.complete_destination();
        city.open(world,rider);
        update();
        check(links.selection==i && links.at_stop && links.near_rider && links.title==lot.name &&
              links.size()>0 && links.size()<=int(links.rows.size()) && !city.destination && city.selected<0,
              "no onward choice or wrong outdoor stop");
        ++outdoor;
        bool next=false,entry=false;
        for (int j=0;j<links.size();++j) {
            const auto& row=links.rows[j];
            if (row.kind==RideLinks::Destination) {
                const auto& p=city.labels[row.index];
                const auto distance=RideLinks::nearby(rider,p.target(&world));
                check(!next && p.name!=lot.name && p.access!=CityLabel::NoStop &&
                      distance>=75 && distance<=650,"invalid onward stop");
                next=true;
                ++onward;
            } else if (row.kind==RideLinks::Road) {
                const auto& section=roads.sections().at(row.index);
                check(!entry && RideLinks::nearby(rider,section.gates.front().pos)<220,
                      "repeated or distant entrance");
                entry=true;
                ++entrances;
            }
        }
        check(next && entry==!roads.sections().empty(),"missing destination or incorrect road availability");
        update(3);
        check(!links.at_stop,"passing a stop opened departure actions");
    }
    if (outdoor) std::cout<<world.campus()<<" stops="<<outdoor<<" onward="<<onward<<" entrances="<<entrances<<'\n';
    rider={};
    links={};
    city={};
    city.open(world,rider);
    for(int i=0;i<int(city.labels.size());++i) {
        const auto& point=city.labels[i];
        if(point.kind!=CityLabel::Viewpoint) continue;
        city.selected=i;
        update();
        const auto choices=links.size();
        for(int k=0;k<choices;++k) {
            const auto& row=links.rows[k];
            const Vec3 p{point.x,point.y,point.z};
            if(row.kind==RideLinks::Road) {
                const auto& first=roads.sections().at(row.index).gates.front();
                check(RideLinks::nearby(p,first.pos)<42,"distant scenery trail");
            } else {
                check(row.kind==RideLinks::Trial,"viewpoint misidentified as delivery site");
                const auto& course=prep.courses.at(row.index);
                check(!course.reverse && course.laps==1 && std::any_of(course.route.gates.begin(),course.route.gates.end(),
                    [&](const auto& g){return RideLinks::nearby(p,{g.pos.x,g.pos.y+g.rise,g.pos.z})<24;}),
                    "distant scenery course");
            }
        }
        city.command(CityMap::Navigate,&world);
        rider={point.x,point.y,point.z};
        check(city.destination_index==i && city.arrived(world,rider,0),"missing scenic arrival");
        city.complete_destination();
        city.open(world,rider);
        update();
        check(links.selection==i && links.at_stop && links.near_rider && !city.destination && city.selected<0,
              "lost onward ride after arriving at scenery");
        int next_index=-1;
        for(const auto& row:links.rows) if(row.kind==RideLinks::Destination) {
            check(next_index<0 && row.index>=0 && row.index<int(city.labels.size()),"invalid scenic destination");
            next_index=row.index;
        }
        check(next_index>=0 && next_index!=i,"no next destination after scenic stop");
        const auto& next=city.labels[next_index];
        const auto target=next.target(&world);
        check(next.name!=point.name && next.access!=CityLabel::NoStop &&
              std::hypot(target.x-rider.x,target.z-rider.z)>=75,"bad scenic suggestion");
        std::cout<<"scenic "<<point.id<<" choices="<<choices<<" on arrival="<<links.size()
                 <<" next="<<next.name<<'\n';
        update(3);
        check(!links.at_stop && std::none_of(links.rows.begin(),links.rows.end(),
              [](const auto& row){return row.kind==RideLinks::Destination;}),"departure while moving");
        city.destination=rider;
        update();
        check(!links.size(),"scenery over active navigation");
        city.destination.reset();
        rider.y+=4;
        update();
        check(!links.size() || city.labels[links.selection].kind!=CityLabel::Viewpoint,"scenery on another deck");
    }
    rider={};
    int landmarks=0,deliveries=0,entries=0,along=0,nearby=0,shared=0,paged=0;
    for(int i=0;i<int(city.labels.size());++i) {
        const auto& point=city.labels[i];
        if(point.kind!=CityLabel::Landmark) continue;
        ++landmarks;
        city.selected=i;
        update();
        for(int k=0;k<links.size();++k) {
            const auto& row=links.rows[k];
            if(row.kind==RideLinks::Delivery) {
                check(row.index>=0 && row.index<int(sites.size()) && sites[row.index].id==point.id,"wrong delivery site");
                ++deliveries;
            } else if(row.kind==RideLinks::Road) {
                const auto& gate=roads.sections().at(row.index).gates.front();
                check(RideLinks::nearby({point.x,point.y,point.z},gate.pos)<42,"wrong road entrance");
                ++entries;
            } else {
                const auto& course=prep.courses.at(row.index);
                check(!course.reverse && course.laps==1 && std::any_of(course.route.gates.begin(),course.route.gates.end(),
                    [&](const auto& g){return RideLinks::nearby({point.x,point.y,point.z},
                        {g.pos.x,g.pos.y+g.rise,g.pos.z})<24;}),"distant checkpoint");
                ++nearby;
            }
        }
    }
    check(landmarks==deliveries,"landmark without matching delivery");
    if(landmarks) {
        const auto& p=city.labels[city.selected];
        city.selected=-1;
        rider={p.x,p.y,p.z};
        update();
        check(links.near_rider && links.size() && links.title==p.name && city.selected<0 && !city.destination,
              "missing nearby place or unexpected map selection");
        rider.y+=4;
        update();
        check(!links.size(),"nearby activity on a different deck");
        rider.y=p.y;
        city.destination=rider;
        update();
        check(!links.size(),"nearby suggestion over active navigation");
        city.destination.reset();
    }
    city.pin=city.center;
    update();
    check(!links.open && !links.size(),"unrelated map pin got activities");
    city.pin.reset();
    survey.open(city,roads,progress,{},world,prep.exploration_network.get());
    survey.apply(city,roads,ExplorationMap::All);
    for(int i=0;i<int(survey.items.size());++i) {
        survey.focus(city,roads,i);
        update();
        const auto& s=roads.sections().at(survey.choice());
        bool found=false;
        double previous_length=0;
        std::vector<int> matches;
        for(int k=0;k<links.size();++k) {
            const auto& row=links.rows[k];
            if(row.kind==RideLinks::Delivery) {
                check(row.index>=0 && row.index<int(sites.size()),"bad roadside destination");
                const auto& site=sites[row.index];
                check(std::any_of(s.gates.begin(),s.gates.end(),[&](const auto& g){
                    return RideLinks::nearby({site.x,site.y,site.z},g.pos)<24;}),"unrelated destination");
            } else {
                check(row.kind==RideLinks::Trial && std::find(matches.begin(),matches.end(),row.index)==matches.end(),
                      "duplicate road preview");
                const auto& c=prep.courses.at(row.index);
                check(c.route.length_m>=previous_length,"road previews not shortest first");
                previous_length=c.route.length_m;
                matches.push_back(row.index);
                check(c.laps==1 && Exploration::follows(world,c.route,s),"wrong course for road");
                if(!found && !along) {
                    auto stale=c.route;
                    stale.map_revision+="!";
                    check(!Exploration::follows(world,stale,s),"another revision");
                    stale=c.route;
                    stale.campus+="!";
                    check(!Exploration::follows(world,stale,s),"another map");
                }
                found=true;
                ++along;
            }
        }
        check(found || s.course_id.empty(),"missing fixed course");
        int expected=0;
        for(const auto& c:prep.courses)
            if(c.laps==1 && Exploration::follows(world,c.route,s)) ++expected;
        check(expected==int(matches.size()),"omitted a same-direction route");
        if(matches.size()>1) ++shared;
        if(links.pages()>1) {
            ++paged;
            links.open=true;
            for(int page=1;page<links.pages();++page) {
                links.turn_page(1);
                check(links.page()==page && links.cursor<links.size(),"invalid route page");
            }
            links.turn_page(1);
            check(links.page()==links.pages()-1,"last page overflow");
            while(links.page()) links.turn_page(-1);
            check(!links.cursor && !city.destination,"preview moved map destination");
            links.open=false;
        }
    }
    if(roads.sections().empty()) {
        update();
        check(!links.size(),"empty exploration got road activities");
    } else if(!prep.courses.empty()) check(along>0,"no associated courses");
    std::cout<<"place links: delivery="<<deliveries<<" trial="<<nearby<<" entrances="<<entries<<" matches="<<along<<" shared="<<shared<<" paged="<<paged<<'\n';
}

bool missed_gate(MapWorldQuery& world,const CustomRoute& route,const SimParams& params) {
    check(route.starts_before_gate && route.gates.size()>1,"expected a run-up");
    TimeTrialSession trial;
    trial.start_route(route,BudgetClass::Open,"day",{},0,false,true);
    Rider r;
    auto move=[&](const RouteGate& gate,double from,double to,double side,double rise) {
        auto point=[&](double distance) {
            Vec3 p=gate.pos;
            p.x+=gate.forward.x*distance+gate.side.x*side;
            p.z+=gate.forward.z*distance+gate.side.z*side;
            p.y=world.ride_elevation(p.x,p.z)+kRoadY+rise;
            return p;
        };
        r.position=point(to);
        return trial.step(point(from),r,world,params.clock.step_ms).gate_crossed;
    };
    const auto& g=route.gates.front();
    check(!move(g,1,.5,0,g.rise) && !move(g,.5,1,0,g.rise) &&
          !move(g,-.1,.1,g.half_width+6,g.rise) && trial.gate_miss()==GateMiss::None,"nearby turn or bypass");
    check(!move(g,.1,-.1,0,g.rise) && trial.gate_miss()==GateMiss::Reversed && trial.next_gate()==0,"reverse miss");
    for (int tick=0;tick<510;++tick) trial.step(r.position,r,world,params.clock.step_ms);
    check(trial.gate_miss()==GateMiss::None,"stale warning");
    check(!move(g,-.1,.1,g.half_width+1.9,g.rise) && trial.gate_miss()==GateMiss::Outside,"wide miss");
    const auto before=trial.elapsed_ms();
    check(move(g,-.1,.1,0,g.rise) && trial.next_gate()==1 && trial.gate_miss()==GateMiss::None &&
          std::abs(trial.elapsed_ms()-before-params.clock.step_ms)<1.e-6,"legal pass changed time or retained hint");
    trial.retry(BudgetClass::Open,"day",{},0);
    check(!move(g,.1,-.1,0,g.rise) && trial.gate_miss()==GateMiss::Reversed,"retry reverse");
    trial.retry(BudgetClass::Open,"day",{},0);
    check(trial.gate_miss()==GateMiss::None,"retry did not clear hint");
    for (const auto& gate:route.gates) {
        const auto deck=world.flyover_at(gate.pos.x,gate.pos.z);
        if (gate.rise<2 || !deck) continue;
        auto pair=route;
        pair.gates={gate,gate};
        pair.gates.back().rise=0;
        trial.start_route(pair,BudgetClass::Open,"day",{},0,false,true);
        check(!move(gate,-.1,.1,0,0) && trial.gate_miss()==GateMiss::NeedUpper,"rode beneath bridge");
        check(move(gate,-.1,.1,0,gate.rise) && trial.gate_miss()==GateMiss::None,"bridge pass");
        check(!move(gate,-.1,.1,0,gate.rise) && trial.gate_miss()==GateMiss::NeedLower,"rode over ground gate");
        const auto at=trial.elapsed_ms();
        check(trial.return_to_track(r,world,params) && trial.gate_miss()==GateMiss::None &&
              trial.next_gate()==1 && trial.elapsed_ms()==at+2000,"rejoin retained hint or changed penalty");
        std::cout<<"[PASS] wrong levels, manual recovery and 2 s penalty "<<route.id<<'\n';
        return true;
    }
    return false;
}

void challenge(MapWorldQuery& world,const CustomRoute& route,ActivityProgress& p,
               const fs::path& blocked_pb = {}) {
    TimeTrialSession trial;
    if (!blocked_pb.empty()) trial.set_save_root(blocked_pb.string());
    trial.start_route(route,BudgetClass::Open,"day",{},1,false,blocked_pb.empty());
    if (!blocked_pb.empty()) {
        auto temporary = fs::path(trial.record_path_for(route,BudgetClass::Open,"day"));
        temporary += ".tmp";
        check(fs::create_directories(temporary),"blocked PB fixture");
    }
    trial.start_speed_challenge();
    Rider rider;
    auto cross=[&](const auto& g,double v) {
        const auto start=rider.position;
        const Vec3 before{g.pos.x-.05*g.forward.x,g.pos.y+g.rise,g.pos.z-.05*g.forward.z};
        if (trial.next_gate()>0) {
            // Feed every intermediate step. Skipping the ride to a gate is
            // a teleport and must not qualify as a continuous speed interval.
            const int steps=std::max(1,int(std::ceil(std::hypot(before.x-start.x,before.z-start.z)*6)));
            for (int i=1;i<=steps;++i) {
                const double t=double(i)/steps;
                const auto prev=rider.position;
                rider.position={mix(start.x,before.x,t),mix(start.y,before.y,t),mix(start.z,before.z,t)};
                trial.step(prev,rider,world,1000./120);
            }
        }
        rider.position={g.pos.x+.05*g.forward.x,g.pos.y+g.rise,g.pos.z+.05*g.forward.z};
        rider.speed=v;
        return trial.step(before,rider,world,1000./120).gate_crossed;
    };
    trial.step({},rider,world,1000./120);
    check(!cross(route.gates[1],10),"skipped gates accepted");
    rider.lateral_speed=2./3.6;
    check(std::hypot(9.9/3.6,rider.lateral_speed)*3.6>10,"side-slip fixture");
    for (const auto& g:route.gates) check(cross(g,9.9/3.6),"slow gate");
    rider.lateral_speed=0;
    check(trial.speed_result()->first_slow_from==1 &&
          speed_caption(*trial.speed_result(),VehicleId::Bike).find("1→2")!=std::string::npos &&
          speed_caption(*trial.speed_result(),VehicleId::Bike).find("9.9")!=std::string::npos,
          "forward speed or first slow interval lost");
    check(speed_progress({},VehicleId::Trail,19.99/3.6,true).find("19.9  目标 20")!=std::string::npos &&
          speed_progress({},VehicleId::Bike,31.48/3.6,true).find("31.5")!=std::string::npos,
          "speed precision or motorcycle threshold");
    check(trial.speed_result()->verdict==SpeedVerdict::Slow && trial.phase()==TrialPhase::Finished,
          "slow ride lost its time");
    if (!blocked_pb.empty())
        check(trial.last_was_new_pb() && trial.last_pb_save_failed() &&
              trial.last_record() && trial.pb_record() && trial.best_ghost(world),
              "failed PB save lost the real result or its ghost");
    const auto first=trial.speed_result()->attempt;
    trial.retry(BudgetClass::Open,"day",{},1);
    check(trial.speed_result()->attempt!=first && trial.speed_result()->metrics.gates==0 &&
          !trial.speed_result()->first_slow_from &&
          speed_progress(*trial.speed_result(),VehicleId::Bike,9.99/3.6,true).find("9.9  目标 10")!=std::string::npos,
          "stale attempt or speed rounded up to threshold");
    trial.step({},rider,world,1000./120);
    for (const auto& g:route.gates) check(cross(g,10),"fast gate");
    auto result=*trial.speed_result();
    check(result.verdict==SpeedVerdict::Passed && collect_speed(p,result,false) &&
          !collect_speed(p,result,false),"duplicate credit");
    check(speed_caption(result,VehicleId::Bike,true).find("不计成就")!=std::string::npos &&
          speed_caption(result,VehicleId::Bike,false).find("保速达成")!=std::string::npos,
          "unranked and ranked speed finishes must differ");
    ++result.rules;
    check(!collect_speed(p,result,true),"unsupported rule");
    trial.enter_free_ride();
    check(!trial.speed_result(),"abandoned run");
}

void archive(const fs::path& root,ActivityProgress progress) {
    ProfileArchive profiles(root);
    const auto active=profiles.active();
    const auto file=active/"activities.json";
    check(save_player_profile({},(active/"profile.json").string()),"archive profile");
    ActivityProgress empty,restored;
    ActivitySaveSession session;
    check(session.open(file.string(),empty) && !fs::exists(file),"first activity profile");
    session.changed();
    check(session.flush(empty) && restored.load(file.string()) && restored==empty,"empty activity profile");
    progress.discovered["whut"].insert("unknown-marker");
    ++progress.attempts;
    ++progress.wins;
    ++progress.total_deliveries;
    progress.best_streak=std::max(1,progress.best_streak);
    const auto temp = fs::path(file.string()+".tmp");
    check(fs::create_directory(temp),"blocked activity temp fixture");
    session.changed();
    check(!session.flush(progress) && session.pending() && restored.load(file.string()) && restored==empty,
          "transient write failure preserved old activity data");
    check(fs::remove(temp) && session.flush(progress) && !session.pending() &&
          restored.load(file.string()) && restored==progress,"retry activity before backup");

    ActivitySaveSession unreadable;
    ActivityProgress during_failure;
#ifdef _WIN32
    const auto lock=CreateFileW(file.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(lock!=INVALID_HANDLE_VALUE,"lock activity profile");
    const bool refused=!unreadable.open(file.string(),during_failure);
    CloseHandle(lock);
    check(refused,"locked profile refused");
#else
    const auto held=active/"held-activities.json";
    fs::rename(file,held);
    check(fs::create_directory(file),"temporarily unreadable activity file");
    check(!unreadable.open(file.string(),during_failure),"unreadable profile refused");
    check(fs::remove(file),"release unreadable fixture");
    fs::rename(held,file);
#endif
    during_failure.discovered["whut"].insert("new-session-marker");
    unreadable.changed();
    check(unreadable.protected_file() && !unreadable.flush(during_failure) &&
          restored.load(file.string()) && restored==progress,"read failure must protect entire session");

    const auto invalid_path = root / std::string(33000,'x');
    std::error_code status_error;
    const bool invalid_exists=fs::exists(invalid_path,status_error);
    check(!invalid_exists,"invalid status fixture");
    if (status_error) {
        ActivitySaveSession inaccessible;
        check(!inaccessible.open(invalid_path.string(),during_failure) && inaccessible.protected_file(),
              "initial status error must protect session");
    }
    const auto backup=root/"progress.zip";
    profiles.backup(backup);
    profiles.restore(backup);
    check(restored.load((ProfileArchive(root).active()/"activities.json").string()) && restored==progress,
          "archive round trip");
    progress.discovered["@explore:2:roads:any"].insert("unknown");
    check(progress.save(file.string()),"future fixture");
    const auto snapshot=to_json_string(parse_json_file(file.string()));
    ActivitySaveSession unknown;
    check(!unknown.open(file.string(),empty),"unknown activity rules protected");
    unknown.changed();
    check(!restored.load(file.string()) && !empty.save(file.string()) &&
          !unknown.flush(empty) &&
          snapshot==to_json_string(parse_json_file(file.string())),"future rule protection");
    std::ofstream(file)<<"{";
    ActivitySaveSession corrupt;
    check(!corrupt.open(file.string(),empty),"corrupt activity file protected");
    corrupt.changed();
    check(!restored.load(file.string()) && !empty.save(file.string()) &&
          !corrupt.flush(empty) && fs::file_size(file)==1,"corrupt save");
}
}
int main(int argc,char** argv) try {
    const bool scan=argc==2 && std::string_view(argv[1])=="--nearby";
    check(argc==1 || scan,"usage: forzero_exploration_check [--nearby]");
    const auto stamp=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root=fs::path("build/scratch/explore-check")/stamp;
    check(fs::create_directories(root),"scratch isolation");
    const auto params=load_sim_params("assets/physics/ride.json");
    ActivityProgress awards;
    for (const std::string id:{"whut","bloomsbury","tai-tam-tuk","shunde2","gdut","shunde","zzu","yuehai"}) {
        MapWorldQuery world("assets/maps/"+id+"/world.fzwq",params.flyover_clearance);
        RacePrep prep;
        prep.set_map(world);
        std::cout<<id<<" sections="<<prep.exploration.sections().size()<<std::endl;
        ActivityProgress p;
        ride(prep.exploration,p);
        recommendations(world,prep,p,scan);
        place_links(world,prep,p);
        if(id=="tai-tam-tuk") {
            for(bool reversed:{false,true}) {
                const auto* bridge=find_official_course(prep.courses,"pumping-station-flyover",reversed,1);
                check(bridge,"missing bridge fixture");
                check(missed_gate(world,bridge->route,params),"missing multi-level gate");
                int covered=0;
                const auto& roads=prep.exploration.sections();
                for(std::size_t i=0;i<roads.size();++i) {
                    if(!roads[i].id.starts_with(bridge->route.id+"/")) continue;
                    ActivityProgress fresh;
                    ride(prep.exploration,fresh,i,&world);
                    ++covered;
                }
                check(covered>=2,"bridge approach or exit missing");
            }
        }
        if (id=="whut") {
            off_road(prep.exploration,world);
            missed_gate(world,prep.courses.front().route,params);
            awards=p;
            challenge(world,prep.courses.front().route,awards,root/"blocked-pb");
            for (const auto& course:prep.courses) if (course.laps>1) {
                challenge(world,course.route,awards);
                std::cout<<"multi-lap gates="<<course.route.gates.size()<<'\n';
                break;
            }
            prep.exploration.prepare(world,nullptr,{});
            check(prep.exploration.status()==segments::Status::Missing && prep.exploration.sections().empty(),
                  "missing data");
            recommendations(world,prep,p,scan);
            place_links(world,prep,p);
        }
    }
    {
        MapLibrary library(root/"library");
        library.load();
        auto local=library.prepare("tools/map-kit/scripts/fixtures/harbor-ugc.json");
        check(library.install(local),"local map");
        std::vector<MapDescriptor> catalog;
        library.publish(catalog);
        MapWorldQuery world(local->desc.world_path,params.flyover_clearance);
        RacePrep prep;
        prep.set_map(world);
        std::cout<<world.campus()<<" sections="<<prep.exploration.sections().size()<<std::endl;
        ActivityProgress p;
        ride(prep.exploration,p);
        recommendations(world,prep,p,scan);
        place_links(world,prep,p);
        const auto& route=prep.courses.front().route;
        missed_gate(world,route,params);
        check(speed_section(route,VehicleId::Bike).find(local->hash)!=std::string::npos &&
              p.discovered.begin()->first.find(local->hash)!=std::string::npos,"local revision content identity");
        challenge(world,prep.courses.front().route,awards);
    }
    archive(root/"profile",awards);
    std::cout<<"exploration and archive passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
