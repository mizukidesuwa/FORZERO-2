#include "race/phone.hpp"
#include "race/story_day.hpp"
#include "world/bus_ride.hpp"
#include "world/map_world_query.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>

using namespace forzero;
using namespace forzero::school;
namespace {
void require(bool ok, string why) {
    if (!ok) throw std::runtime_error(why);
}
void compare_calendar() {
    // The JS exporter computes the same digest over all fields in draw order.
    uint32_t hash=2166136261u;
    for (int day=0;day<2000;++day) {
        Calendar c;
        c.prepare(day,3141592653u,false,{});
        string row=string(c.lesson.id)+","+string(c.lesson.node)+","+c.meeting+","+
            to_string(c.cancelled)+","+to_string(!c.previous.empty())+","+to_string(c.rain)+","+
            to_string(c.hidden)+","+to_string(c.road_limit);
        for (auto& plan : c.plan) row+=","+plan.id+","+to_string(plan.at)+","+to_string(plan.until);
        for (unsigned char b : row+"\n") hash=(hash^b)*16777619u;
    }
    require(hash==315402118u,"calendar diverged from WHUT revision 4, digest "+to_string(hash));
    require(std::abs(advance(476,210,false)-485)<1e-8,"roll deadline");
    require(std::abs(advance(476,310,false)-532)<1e-8,"bus skip");
    require(study_options(1110)==std::vector<int>{1180,1210,1275},"reserve seat");
    require(study_options(1346).empty(),"closing time");
}
void check_rides() {
    Day d;
    d.begin(0,42);
    d.minute=486;
    d.pos=point("main");
    require(d.goal().empty() && d.morning(),"late automatic navigation");
    require(!d.step(.64,0,0,false) && !d.step(.1,1.2,0,false),"stop hold");
    require(d.step(.65,0,0,false) && d.scene=="late","late ride");
    d.begin(0,42);
    d.minute=540;
    d.agenda();
    require(d.absent() && d.letter("missed0") && d.letter("seat")->status=="已过期","missed notes");
    d.begin(0,42);
    d.event="bus0";
    d.pos=point("jh");
    require(!d.step(7,0,0,false),"shuttle required");
    require(!d.step(25,0,0,true) && d.step(.65,0,0,false) && last(d.done,"bus0")==0,"shuttle arrival");
    d.begin(1,42);
    require(d.available(*find(roadside,"bus1")) && !d.available(*find(roadside,"bus0")),"event chain");
    d.begin(2,42);
    d.event="keys2";
    d.pos=point("dorm");
    d.step(.1,7,0,false);
    require(d.step(.65,0,0,false) && last(d.skipped,"keys2")==2,"slow ride");
    d.begin(3,42);
    d.minute=708;
    d.pos=point("main");
    d.road_speed=12;
    d.depart("food");
    d.pos=d.destination();
    require(d.step(.1,5,0,false) && d.scene=="thanks","delivery");
    d.begin(4,42);
    require(d.letter("friend0"),"next-day invitation");
    d.decisions["life-alarm"]=d.done["life-alarm"]=4;
    d.begin(5,42);
    d.minute=540;
    d.agenda();
    require(d.cal.early && d.letter("next-life-alarm"),"next-day alarm");
    d.depart("food");
    require(d.step(1000,0,0,false) && d.scene=="cold","delivery timeout");
    bool delivered=false;
    for (int i=0;i<100 && !delivered;++i) {
        d.begin(0,i);
        d.messages(100);
        if (d.box.id.empty()) continue;
        auto id=d.box.id;
        d.elapsed=49;
        d.messages(0);
        require(d.box.id.empty() && d.letter(id)->status=="已过期","road expiry");
        delivered=true;
    }
    require(delivered,"no roadside mail");
}
void check_event_pool() {
    int invitations=0, chats=0;
    for (auto& e : roadside) {
        require(find(places,e.origin) && !e.title.empty() && !e.body.empty() && !e.answer.empty(),string(e.id));
        if (e.mode.empty()) {
            require(!e.follow.empty(),string(e.id));
            ++chats;
            continue;
        }
        require(find(places,e.target) && !e.end.empty(),string(e.id));
        Day d;
        d.begin(0,42);
        d.pos=point(e.origin);
        d.event=e.id;
        if (e.mode=="shuttle") {
            require(!d.step(10,0,0,true),string(e.id)+" onboard");
        }
        if (!e.via.empty()) {
            d.pos=point(e.via);
            require(!d.step(.5,2,0,false) && d.via,string(e.id)+" waypoint");
        }
        d.pos=point(e.target);
        require(d.step(e.mode=="stay"?4.:.65,0,0,false) &&
                d.scene=="report" && last(d.done,e.id)==0,string(e.id)+" report");
        ++invitations;
    }
    require(invitations==54 && chats==7,"roadside pool");
    for (auto& item : life) {
        Day d;
        d.begin(1,43);
        d.decisions[string(item.id)]=d.done[string(item.id)]=0;
        d.minute=540;
        d.agenda();
        auto id="next-"+string(item.id);
        require(d.letter(id) && !item.next_a.empty() && !item.next_b.empty(),id);
        Day resume;
        resume.load(d.json());
        require(resume.letter(id),id+" after resume");
    }
}
void check_bus(const string& save) {
    MapWorldQuery world("assets/maps/whut/world.fzwq");
    BusRide bus;
    bus.reset(world);
    require(bus.stops().size()==4,"WHUT stops");
    for (int a=0;a<4;++a) for (int b=0;b<4;++b) {
        if (a==b) continue;
        Phone p;
        p.open(true);
        p.page("whut",0,0);
        require(p.select("start")=="start","start before shuttle");
        auto origin=bus.stops()[a].position;
        require(bus.command(BusRide::Action,origin) && bus.command(BusRide::Select+b,origin),"board");
        auto full=bus.seconds_left();
        auto dt=full*.4;
        bus.tick(dt);
        auto pose=bus.take_pose();
        require(pose.has_value(),"bus pose");
        p.step(dt,pose->position,pose->heading,0,0,true);
        p.track_bus(bus);
        require(p.save(save),"save aboard");
        Phone resume;
        BusRide restored;
        restored.reset(world);
        require(resume.load(save),"restore aboard");
        resume.open(true);
        resume.page("whut",0,0);
        require(resume.select("start")=="start" && resume.resume_bus(restored),"resume bus");
        auto next=restored.take_pose();
        require(next && distance(next->position,pose->position)<1e-8 &&
                std::abs(next->heading-pose->heading)<1e-8,"shuttle pose mismatch");
        resume.skip_bus(restored.seconds_left());
        require(std::abs(resume.game_minute()-advance(476,full,false))<1e-8,"shuttle time mismatch");
        bus.tick(bus.seconds_left()+.01);
        require(!bus.active(),"shuttle route end");
    }
}
void check_phone(const string& save) {
    Phone p;
    auto page=[&](){return p.page("whut",0,0);};
    auto pick=[&](string id) {
        auto view=page();
        for (auto& row : view.rows) if (row.id==id) return p.select(id);
        throw std::runtime_error("missing "+id+" in "+view.title+" "+view.body);
    };
    p.open(true);
    require(pick("start")=="start" && p.unread()==2,"initial messages");
    require(p.step(.1,p.position(),p.heading(),0,0,false,12)==false,"initial step");
    p.open();
    pick("messages");
    pick("chat:室友阿哲");
    require(p.unread()==1,"read one thread");
    pick("place:lesson");
    require(p.preview() && p.target() && distance(*p.preview(),*p.target())<.01,"location");
    p.back();
    pick("reply:seat:ok");
    require(p.select("reply:seat:no").empty() && page().body.find("在路上了")!=string::npos,"stale reply");
    require(p.save(save) && p.save(save),"replace save");
    p=Phone{};
    require(p.load(save) && !p.active(),"load snapshot");
    p.open(true);
    require(pick("start")=="start" && p.unread()==1,"resume");
    require(p.step(.66,*p.target(),0,0,20,false,12) && page().title=="同桌","class arrival");
    pick("resume");
    auto rest=[&]() { p.open(); pick("schedule"); pick("trip:rest"); pick("yes"); };
    rest();
    rest();
    require(p.minute()==708,"noon");
    p.open();
    pick("messages");
    pick("chat:室友阿哲");
    pick("place:jianhu");
    require(p.preview() && distance(*p.preview(),drop_off())<1e-8 && !p.target(),"preview without commitment");
    p.back();
    pick("reply:lunch:yes");
    require(p.hint().find("午饭")!=string::npos,"meal accepted");
    p.open();
    pick("schedule");
    pick("trip:free");
    p.back();
    require(p.hint().find("午饭")!=string::npos,"abort route change");
    require(p.step(.01,*p.target(),0,2,100) && page().title=="室友","meal delivered");
    pick("resume");
    while (p.minute()<1150) rest();
    p.open();
    pick("schedule");
    pick("place:library");
    pick("trip:library");
    require(p.step(.66,*p.target(),0,0,200),"library arrival");
    pick("until:1181");
    require(page().body.find("30 分钟")!=string::npos,"study duration");
    pick("resume");
    require(p.step(.66,point("mall"),0,0,300) && pick("arcade")=="arcade","arcade entrance");
    VenueSession venue;
    venue.play_arcade(false);
    require(!p.venue(VenueAction::Stay),"pause");
    require(p.venue(venue.choose("skip",p.game_minute(),p.ledger())) && p.ledger()->total()==4,"arcade purchase");
    pick("resume");
    auto summary=[&]() { p.open(); pick("schedule"); pick("trip:sleep"); if (page().title=="确认安排") pick("yes"); };
    summary();
    require(page().body.find("30 分钟")!=string::npos && p.minute()==1380,"summary");
    pick("resume");
    require(!p.step(1,point("mall"),0,0,301) && p.minute()==1380,"night ride");
    p.open(true);
    pick("exit");
    p.open(true);
    pick("trial");
    require(p.minute()==476 && p.ledger()->total()==0 && p.unread()==2,"separate preview");
    require(p.save(save) && p.load(save),"reload ledger");
    p.open(true);
    pick("start");
    require(p.minute()==1380 && p.ledger()->total()==4,"restore personal ledger");
    summary();
    require(pick("next")=="start" && p.minute()<480 && p.ledger()->total()==0,"tomorrow");
    std::ofstream(save)<<"{}";
    require(!p.load(save) && p.active(),"reject bad save transactionally");
}
}
int main() {
    auto path=std::filesystem::temp_directory_path()/("forzero-phone-"+to_string(std::random_device{}())+".json");
    try {
        compare_calendar();
        check_event_pool();
        check_rides();
        check_bus(path.string());
        check_phone(path.string());
        std::filesystem::remove(path);
        std::cout<<"WHUT Day revision 4: 2000 schedules, rides, phone, diary and preview passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<"\n";
        std::error_code ignored;
        std::filesystem::remove(path,ignored);
        return 1;
    }
}
