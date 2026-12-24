#include "race/phone.hpp"
#include "render/hud_overlay.hpp"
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
    require(d.absent() && d.letter("missed0") && d.letter("seat")->status==Phase::Expired,"missed notes");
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
        require(d.box.id.empty() && d.letter(id)->status==Phase::Expired,"road expiry");
        delivered=true;
    }
    require(delivered,"no roadside mail");
}
void check_boundaries() {
    Day d;
    d.begin(0,42);
    require(d.timeline.respond("seat","no",true),"decline seat");
    d.minute=484.995;
    d.pos=point("main");
    require(!d.step(.3,0,0,false) && d.step(.36,0,0,false) && !d.late &&
            d.letter("seat")->status==Phase::Declined && d.reply("seat")=="no","seat and roll independent");
    d.begin(0,42);
    d.minute=484.995;
    d.pos=point("main");
    require(!d.step(.3,0,0,false) && !d.step(.1,2,0,false) && d.step(.65,0,0,false) &&
            d.late,"interrupted arrival cannot carry deadline credit");
    d.begin(0,42);
    d.minute=720;
    d.agenda();
    require(d.timeline.respond("notice","join",false),"meeting invitation");
    d.depart("horse");
    d.depart("mall");
    d.minute=875;
    d.agenda();
    require(!d.completed("notice") && d.reply("notice")=="join","navigation changed commitment");
    const auto absent=d.summary();
    Day reopened;
    reopened.load(d.json());
    require(!reopened.completed("notice") && reopened.summary()==absent,"phantom meeting after reload");
    reopened.pos=point("horse");
    require(reopened.step(.65,0,0,false) && reopened.completed("notice") &&
            reopened.summary()!=absent && reopened.task=="mall","arrival with other navigation");
    Day actual;
    actual.load(reopened.json());
    require(actual.completed("notice") && actual.summary()==reopened.summary(),"meeting restore");
    d.begin(0,42);
    d.minute=875;
    d.pos=point("horse");
    require(d.step(.65,0,0,false) && d.completed("notice") && d.reply("notice").empty(),
            "physical attendance without RSVP");
    d.begin(0,42);
    d.minute=708;
    d.agenda();
    d.timeline.respond("lunch","yes",false);
    d.depart("food");
    d.depart("library");
    d.pos=drop_off();
    require(d.step(d.food_left,0,0,false) && d.completed("lunch") && d.task=="library",
            "inclusive delivery deadline and independent navigation");
    d.begin(0,42);
    d.minute=708;
    d.agenda();
    d.timeline.respond("lunch","yes",false);
    d.depart("food");
    d.pos=drop_off();
    require(!d.step(d.food_left+1,0,0,true) && !d.delivering &&
            d.letter("lunch")->outcome==Outcome::Failed,"bus skips past delivery deadline");
    Day unloaded;
    unloaded.load(d.json());
    require(unloaded.step(.01,0,0,false) && unloaded.scene=="cold" &&
            last(unloaded.done,"favour")!=0,"alighting cannot rescue expired delivery");
    Day legacy;
    auto j=d.json();
    for (auto& [key,val] : j.obj_val) if (key=="letters") {
        for (auto& m : val.arr_val)
            std::erase_if(m.obj_val,[](const auto& kv){return kv.first=="phase";});
    }
    legacy.load(j);
    require(legacy.letter("lunch")->outcome==Outcome::Failed && legacy.reply("lunch")=="yes",
            "old diary response");
}
void check_outings() {
    auto at=[](Day& d,double minute){ d.minute=minute; d.agenda(); };
    auto planned=[&]() {
        Day d;
        d.begin(0,42);
        at(d,1000);
        require(d.answer("ride-invite","go") && d.goal()=="sports","accept two-stop plan");
        return d;
    };
    Day d=planned();
    at(d,1030);
    require(d.letter("ride-wait") && d.waiting_for_me(),"friend arrives independently");
    d.pos=point("sports");
    require(!d.step(.65,0,0,false) && d.can_greet() && !d.completed("ride-invite"),
            "parking must not decide for player");
    require(d.greet() && !d.greet() && d.completed("ride-invite"),"greet exactly once");
    d.scene.clear();
    at(d,1045);
    require(!d.letter("ride-left") && !d.can_greet() && d.can_find_friend(),"separate dinner meeting");
    Day later;
    later.load(d.json());
    at(later,1080);
    require(later.letter("ride-return") && !later.letter("ride-food"),"remember earlier meeting after reload");
    later.pos=point("canteen");
    later.step(.65,0,0,false);
    require(later.greet() && later.summary().find("又碰上")!=string::npos,"second meeting");
    VenueSession canteen;
    require(canteen.enter("whut",later.pos,0),"dinner venue");
    canteen.choose("reganmian",later.minute,&later.ledger);
    later.agenda();
    require(later.summary().find("吃了晚饭")!=string::npos && later.ledger.total()==6,"actual dinner receipt");
    later.begin(1,42);
    at(later,540);
    require(later.letter("ride-yesterday") &&
        describe(later,*later.letter("ride-yesterday")).body.find("那碗面")!=string::npos,"next-day shared memory");

    d=planned();
    at(d,1045);
    require(!d.outing().present(1045) && d.letter("ride-left") && d.goal()=="canteen","departure boundary");
    d.pos=point("sports");
    d.step(1,0,0,false);
    require(!d.greet(),"cannot meet someone already gone");
    at(d,1080);
    d.pos=point("canteen");
    d.step(1,0,0,true);
    require(!d.can_greet(),"no interaction on bus");
    d.step(.65,0,0,false);
    require(d.greet() && d.completed("ride-invite"),"catch up at dinner");

    Day legacy;
    auto old_journal=planned().json();
    std::erase_if(old_journal.obj_val,[](const auto& item){return item.first=="weekly";});
    for (auto& [key,value] : old_journal.obj_val) if (key=="letters")
        std::erase_if(value.arr_val,[](const auto& m){return m.at("id").as_string().starts_with("ride-");});
    old_journal.set("task",JsonValue::make_string(""));
    legacy.load(old_journal);
    at(legacy,1380);
    require(!legacy.weekly && !legacy.letter("ride-invite"),"existing day changed underneath player");
    legacy.begin(1,42);
    require(legacy.weekly,"new timetable not enabled next day");

    Day missed=planned();
    at(missed,1110);
    require(missed.letter("ride-wait") && missed.letter("ride-left") && missed.letter("ride-food") &&
        missed.letter("ride-gone") && !missed.withdraw() && !missed.can_greet() &&
        missed.letter("ride-invite")->outcome==Outcome::Failed && missed.goal().empty(),"jump over outing");
    for (const auto& slot : missed.cal.plan)
        if (slot.until<=1110) require(missed.letter(slot.id) && !missed.letter(slot.id)->pending(),
                                     "rest skipped a scheduled message");
    Day reload;
    reload.load(missed.json());
    require(reload.timeline.entries().size()==missed.timeline.entries().size(),"no duplicate notices");
    reload.begin(1,42);
    at(reload,540);
    require(reload.letter("ride-yesterday") &&
        describe(reload,*reload.letter("ride-yesterday")).body.find("下次")!=string::npos,"missed promise remembered");

    Day cancelled=planned();
    cancelled.depart("mall");
    require(cancelled.withdraw() && !cancelled.withdraw() && cancelled.goal()=="mall","withdraw only specific plan");
    Day restored;
    restored.load(cancelled.json());
    at(restored,1380);
    require(!restored.letter("ride-wait") && !restored.letter("ride-gone") && restored.outing_summary().empty(),
            "no blame for advance notice");
    restored.begin(1,42);
    at(restored,540);
    require(!restored.letter("ride-yesterday"),"no scolding tomorrow");

    for (bool decline : {false,true}) {
        Day free;
        free.begin(0,42);
        at(free,1000);
        if (decline) free.answer("ride-invite","no");
        at(free,1080);
        free.pos=point("canteen");
        free.step(.65,0,0,false);
        require(!free.letter("ride-wait") && free.greet() &&
            free.reply("ride-invite")== (decline?"no":""),"drop in without RSVP");
    }
    bool rain=false;
    for (unsigned seed=0;seed<100 && !rain;++seed) {
        d.begin(5,seed);
        if (!d.cal.rain) continue;
        rain=true;
        at(d,1030);
        require(d.answer("ride-invite","go") && d.goal()=="canteen" && !d.letter("ride-wait"),"rain changes route");
    }
    require(rain,"rain case missing");
    for (int i : {0,1,3,4}) for (int j : {0,1,3,4})
        if (i!=j) require(weekly_course(i,42).id!=weekly_course(j,42).id,"duplicate weekly subject");
    for(int i=0;i<21;++i) {
        Day day;
        day.begin(i,42);
        if (i%7==2 || i%7>=5) {
            require(!day.morning() && !day.absent() && !day.letter("seat") && !day.letter("attendance") &&
                    !day.letter("missed0") && !day.letter("absence"),"free morning marked absent");
            if (i%7>=5) require(day.cal.meeting=="none","weekend meeting");
        } else require(day.cal.lesson.id==weekly_course(i%7,42).id,"weekly course changed");
    }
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
        require(std::abs(resume.exact_minute()-advance(476,full,false))<1e-8,"shuttle time mismatch");
        bus.tick(bus.seconds_left()+.01);
        require(!bus.active(),"shuttle route end");
    }
}
// The rendered phone and the input hit list must agree after text wrapping,
// partial swipes, resizing and scrolling a long imported reply into view.
void check_handset_layout() {
    for (auto [width,height]:{std::pair{320,480},std::pair{414,896},std::pair{896,414},
                              std::pair{1280,720},std::pair{2560,1080},std::pair{1024,1366}}) {
        JourneyView view;
        HudState hud;
        hud.journey.view=&view;
        hud.journey.handset=true;
        hud.input.touch_ui=width<1024;
        hud.env.clock_label="08:03";
        std::vector<UiButton> controls;
        auto render=[&] {
            JourneyLayout layout;
            auto mesh=build_game_hud(hud,width,height,&controls,{},&layout);
            layout.apply_to(view);
            require(!mesh.empty() && mesh.size()%3==0,"phone triangles");
            for (const auto& v:mesh) {
                if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.u) || !std::isfinite(v.v) ||
                    std::abs(v.x)>1.01f || std::abs(v.y)>1.01f) throw std::runtime_error("phone geometry");
            }
            for (const auto& a:controls) {
                require(a.x>=0 && a.y>=0 && a.w>0 && a.h>0 && a.x+a.w<=1.001f && a.y+a.h<=1.001f,
                        "handset hit outside safe area");
                for (const auto& b:controls) if (&a!=&b)
                    require(a.x+a.w<=b.x+.0001f || b.x+b.w<=a.x+.0001f ||
                            a.y+a.h<=b.y+.0001f || b.y+b.h<=a.y+.0001f,"overlapping phone controls");
            }
            require(view.sheets.size()==view.page.rows.size(),"incomplete phone layout");
            for (int i=0;i<int(view.sheets.size());++i) {
                bool hit=std::any_of(controls.begin(),controls.end(),[&](auto& b) {
                    return b.action==UiAction::JourneyPick && b.index==i;
                });
                require(hit==(view.page.rows[i].enabled && view.sheets[i]==view.sheet),"phone hit visibility");
            }
        };
        Phone phone;
        phone.open(true);
        phone.page("whut",0,0);
        phone.select("start");
        phone.open();
        view.page=phone.page("whut",0,0);
        render();
        require(phone.unread()==2 && !view.page.phone.sender.empty(),"preview read a message");
        phone.select("notification");
        view={};
        view.page=phone.page("whut",0,0);
        render();
        require(phone.unread()==1 && view.page.phone.app==HandsetContent::Chat,"notification thread");
        view={};
        view.page=VenueSession{}.places("whut",{},true,phone);
        render();
        view.scroll.by(14);
        render();
        view.scroll.by(view.scroll.limit);
        render();

        view={};
        auto& p=view.page;
        p.phone.app=HandsetContent::Chat;
        p.format=JourneyPage::Message;
        p.title="骑行社";
        for (int i=0;i<32;++i) p.body+="下午到车棚来一趟，顺路捎上打气筒。\n";
        p.rows={{p.body,{},"reply:long"},{"下次吧",{},"reply:short"}};
        render();
        require(view.scroll.limit>0 && view.sheets[0]>view.sheet,"long reply offered before its end");
        bool seen=false;
        for (int i=0;i<32 && view.scroll.offset<view.scroll.limit;++i) {
            view.turn(1);
            render();
            seen|=view.sheets[0]==view.sheet;
        }
        require(seen && view.sheets[1]==view.sheet && view.scroll.offset==view.scroll.limit,"long reply unreachable");
        view.focus=1;
        view.move(-1);
        render();
        require(view.focus==0 && view.sheets[0]==view.sheet,"focus lost in long reply");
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
    require(!p.step(.66,point("mall"),0,0,300),"passing mall does not force arcade");
    p.open();
    pick("schedule");
    pick("place:mall");
    pick("trip:mall");
    require(p.step(.66,point("mall"),0,0,300) && pick("arcade")=="arcade","arcade entrance");
    VenueSession venue;
    venue.play_arcade(false);
    const auto pause_res=venue.choose("pause",p);
    require(pause_res.action==VenueAction::Stay && !pause_res.purchased && !pause_res.open_dialogue &&
            pause_res.story_dirty,"pause");
    const auto skip_res=venue.choose("skip",p);
    require(skip_res.action==VenueAction::ArcadeFinished && skip_res.purchased && skip_res.open_dialogue &&
            skip_res.story_dirty && p.spending_total()==4 && venue.count("whut",p)==1,"arcade purchase");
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
    require(p.minute()==476 && p.spending_total()==0 && p.unread()==2,"separate preview");
    require(p.save(save) && p.load(save),"reload ledger");
    p.open(true);
    pick("start");
    require(p.minute()==1380 && p.spending_total()==4,"restore personal ledger");
    summary();
    require(pick("next")=="start" && p.minute()<480 && p.spending_total()==0,"tomorrow");
    std::ofstream(save)<<"{}";
    require(!p.load(save) && p.active(),"reject bad save transactionally");
}
}
int main() {
    auto path=std::filesystem::temp_directory_path()/("forzero-phone-"+to_string(std::random_device{}())+".json");
    try {
        compare_calendar();
        check_event_pool();
        check_boundaries();
        check_outings();
        check_rides();
        check_bus(path.string());
        check_phone(path.string());
        check_handset_layout();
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
