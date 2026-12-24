#include "race/phone.hpp"
#include "race/story_day.hpp"
#include "world/bus_ride.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

namespace forzero::school {

string name(const Day& d,string_view id) {
    if (id=="lesson") return string(d.cal.lesson.name);
    if (id=="horse") return "飞马广场";
    if (id=="teach4") return "东院教四楼";
    if (id=="library") return "南湖图书馆";
    if (id=="mall") return "佰港城入口";
    if (id=="dorm") return "智园宿舍";
    if (id=="canteen") return "智苑食堂";
    if (id=="sports") return "体育场";
    if (id=="trackE") return "西院运动场";
    return "鉴湖站";
}
// Use the last visible line of the exchange, including replies from either side.
static string message_preview(const Message& msg,const Letter& entry) {
    auto text=msg.body;
    if (msg.mine) text="我　"+text;
    for (const auto& [key,answer]:msg.options) if (entry.reply==key) text="我　"+answer;
    if (!msg.follow.empty()) text=msg.follow;
    return text.substr(0,text.find('\n'));
}
string decimal(double value, int digits) {
    std::ostringstream out;
    out<<std::fixed<<std::setprecision(digits)<<value;
    return out.str();
}
} // namespace forzero::school

namespace forzero {
using namespace school;
struct Phone::Impl {
    std::array<Day,2> days;
    int profile=0;
    bool running=false;
    std::vector<string> pages{"home"};
    mutable JourneyPage current;
    mutable string campus;
    Day& day() { return days[profile]; }
    const Day& day() const { return days[profile]; }
    bool show() {
        if (!day().scene.empty()) pages={"scene"};
        return !day().scene.empty();
    }
    void push(string id) { pages.push_back(std::move(id)); }
    JourneyPage page(double speed,double travel) const;
    string select(string id);
};

Phone::Phone() : state_(std::make_unique<Impl>()) {}
Phone::~Phone() = default;
Phone::Phone(Phone&&) noexcept = default;
Phone& Phone::operator=(Phone&&) noexcept = default;
bool Phone::active() const { return state_->running; }
bool Phone::rain() const { return active() && state_->day().cal.rain; }
int Phone::minute() const { return active()?int(state_->day().minute):-1; }
double Phone::exact_minute() const { return active()?state_->day().minute:-1.; }
double Phone::spending_total() const { return active()?state_->day().ledger.total():0.; }
Vec3 Phone::position() const { return state_->day().pos; }
double Phone::heading() const { return state_->day().heading; }
const VenueLedger* Phone::active_ledger() const { return active()?&state_->day().ledger:nullptr; }
VenueLedger* Phone::mutable_ledger() { return active()?&state_->day().ledger:nullptr; }
double* Phone::mutable_minute() { return active()?&state_->day().minute:nullptr; }
void Phone::open(bool story) { state_->pages={story?"story":"home"}; state_->current={}; }
bool Phone::dialogue() const { return state_->pages.back()=="scene"; }
bool Phone::home() const { return state_->pages.back()=="home"; }
bool Phone::story_home() const { return state_->pages.back()=="story"; }
void Phone::suspend() { state_->running=false; open(); }
int Phone::unread() const {
    return active()?state_->day().timeline.unread():0;
}
std::optional<Vec3> Phone::target() const {
    auto& d=state_->day();
    if (!active() || d.goal().empty() || !d.scene.empty() || d.aboard) return {};
    return d.destination();
}
string Phone::hint() const {
    if (!active()) return {};
    auto& d=state_->day();
    auto& c=d.cal.lesson;
    string s=clock(d.minute)+"　";
    if (d.can_greet()) return s+"大齐在附近，打开手机打个招呼";
    if (d.quiet_route) return s+"自由骑行";
    if (d.task=="outing") return s+d.outing_hint();
    if (auto e=d.mission(); e && d.task.empty()) {
        s+=string(e->title)+"　"+string(e->rule);
        if (e->mode=="sprint") s+=" "+clock(std::max(0.,d.seconds_left(*e)));
        if (d.over) s+="　未达标";
    } else if (d.delivering && (d.task=="food" || d.task.empty())) s+="送午饭到鉴湖站　"+clock(std::ceil(d.food_left));
    else if (d.task.empty() || d.task=="lesson") {
        if (d.goal().empty()) return s+"自由骑行";
        s+=string(c.subject)+"　"+string(c.name)+"　"+d.attendance();
    } else {
        s+=name(d,d.task);
        if (d.task=="horse" || d.task=="teach4") s+="　14:35 开会";
    }
    return s;
}
string Phone::alert() const {
    auto& d=state_->day();
    if (active() && d.elapsed-d.last_alert<7) {
        for (auto it=d.timeline.entries().rbegin();it!=d.timeline.entries().rend();++it) if (!it->read) {
            auto msg=describe(d,*it);
            return msg.title+"　"+message_preview(msg,*it);
        }
    }
    if (active() && d.roll() && d.elapsed>=27 && d.elapsed<45)
        return d.cal.previous.empty()?d.cal.notice:"临时换地点，去"+string(d.cal.lesson.name);
    return {};
}
bool Phone::step(double dt,Vec3 pos,double heading,double speed,double travel,bool bus,double road_speed) {
    if (!active()) return false;
    auto& d=state_->day();
    d.pos=pos;
    d.heading=heading;
    d.road_speed=road_speed;
    return d.step(dt,std::abs(speed),travel,bus) && state_->show();
}
void Phone::track_bus(const BusRide& bus) {
    if (!active()) return;
    auto& d=state_->day();
    d.bus_from=bus.onboard()?bus.origin():-1;
    d.bus_to=bus.onboard()?bus.destination():-1;
    d.bus_elapsed=bus.onboard()?bus.elapsed():0;
}
bool Phone::resume_bus(BusRide& bus) {
    if (!active() || bus.active() || bus.choosing()) return false;
    auto& d=state_->day();
    auto n=int(bus.stops().size());
    if (d.bus_from<0 || d.bus_to<0 || d.bus_from>=n || d.bus_to>=n || d.bus_from==d.bus_to) return false;
    auto origin=bus.stops()[d.bus_from].position;
    if (!bus.command(BusRide::Action,origin)) return false;
    if (!bus.command(BusRide::Select+d.bus_to,origin)) {
        bus.command(BusRide::Cancel,origin);
        return false;
    }
    // Position the shuttle without charging time already stored in the diary.
    bus.tick(d.bus_elapsed);
    d.aboard=true;
    track_bus(bus);
    return true;
}
void Phone::skip_bus(double dt) {
    if (!active() || dt<=0) return;
    auto& d=state_->day();
    d.step(dt,0,d.meter,true);
}
bool Phone::apply_venue_action(VenueAction action) {
    if (!active()) return false;
    auto& d=state_->day();
    if (d.scene=="arcade" || d.scene=="replay") {
        if (action==VenueAction::Stay) return false;
        if (action==VenueAction::Close) d.scene=d.scene=="replay"?"again":"";
    }
    if (action==VenueAction::Sleep) {
        d.cancel_food();
        d.cancel_event();
        d.depart();
        d.minute=std::max(1380.,d.minute);
        d.scene="summary";
    } else if (action==VenueAction::Library) {
        d.depart();
        d.scene="study";
    } else if (action==VenueAction::ArcadeFinished) {
        bool encore=d.scene=="replay";
        d.depart();
        d.played=d.visiting=true;
        d.done["game"]=d.day;
        if (encore) { d.replay=true; d.task="dorm"; }
        else d.scene="again";
    }
    d.agenda();
    return state_->show();
}

JourneyPage Phone::Impl::page(double speed,double travel) const {
    auto& d=day();
    auto& view=pages.back();
    JourneyPage p;
    auto add=[&](string title,string id,string detail={}) {
        p.rows.push_back({std::move(title),std::move(detail),std::move(id)});
    };
    auto trip=[&](string title,string action,string detail={}) {
        add(title,"trip:"+action,detail);
    };
    auto place=[&](string id,string time={}) { add(time+name(d,id),"place:"+id,"查看地点"); };
    auto social=[&]() {
        if (d.can_greet()) add("跟大齐打个招呼","greet",d.outing_hint());
        else if (d.can_find_friend())
            trip("导航到碰头地点","outing",d.outing_hint());
        if (d.waiting_for_me()) add("告诉大齐别等我了","withdraw");
    };
    auto stats=decimal(std::abs(speed)*3.6,1)+" 千米每小时　"+decimal(travel/1000,2)+" 公里";
    p.subtitle=running?d.date():"自由骑行";
    if (running) p.phone.weekday=d.day%7;
    if (view=="home") {
        p.format=JourneyPage::Home;
        p.title="手机";
        add("骑行仪表","ride",stats);
        if (running) {
            int n=d.timeline.unread();
            add("消息","messages",n?to_string(n)+" 条未读":"全部已读");
            p.rows.back().badge=n;
            for (auto it=d.timeline.entries().rbegin();it!=d.timeline.entries().rend();++it) {
                if (it->read) continue;
                const auto msg=describe(d,*it);
                p.phone.sender=msg.title;
                p.phone.preview=message_preview(msg,*it);
                break;
            }
            add("掌上吾理","schedule","课表和今日安排");
        }
        if (campus=="whut" || campus=="yuehai" || campus=="bloomsbury") add("地点与消费","venues");
        add("地图","map");
        add("剧情","story",running?"武理的一天":"选择作品");
        if (running && d.can_greet()) add("打招呼","greet","球友大齐");
    } else if (view=="ride") {
        p.phone.app=HandsetContent::Ride;
        p.title="骑行仪表";
        p.body="车速　"+decimal(std::abs(speed)*3.6,1)+" 千米每小时\n本程里程　"+decimal(travel/1000,2)+" 公里";
        add("返回手机","back");
    } else if (view=="story") {
        p.phone.app=HandsetContent::Stories;
        p.title="剧情";
        p.subtitle="武汉理工大学";
        if (campus!="whut") add("武理的一天","whut","前往武汉理工大学");
        else if (!running) {
            add("武理的一天","start",days[0].day<0?"开始正式游玩":"继续　"+days[0].date());
            add("试演武理的一天","trial",days[1].day<0?"独立保存试演进度":"继续　"+days[1].date());
        } else {
            p.subtitle=(profile?"试演　":"正式游玩　")+d.date();
            add("掌上吾理","schedule");
            add("退出剧情","exit","保留进度，返回自由骑行");
            add("重新开始今天","restart");
        }
    } else if (view=="week") {
        p.phone.app=HandsetContent::Week;
        p.title="本周早课";
        constexpr const char* labels[]{"周一","周二","周三","周四","周五","周六","周日"};
        for (int i=0;i<7;++i) {
            p.body+=i==d.day%7?"今天　":string(labels[i])+"　";
            string morning;
            if (free_morning(i)) morning=i>=5?"休息":"上午没课";
            else if (i==d.day%7 && d.cancelled()) morning="停课";
            else {
                auto c=i==d.day%7?d.cal.lesson:weekly_course(i,d.seed);
                morning=string(c.subject)+"　"+string(c.name);
            }
            p.phone.mornings.push_back(morning);
            p.body+=morning+"\n";
        }
        p.phone.week_note="08:00 上课，临时调课看班群。";
        p.body+="\n"+p.phone.week_note;
        add("返回今日安排","back");
    } else if (view=="schedule") {
        p.phone.app=HandsetContent::Schedule;
        auto& c=d.cal.lesson;
        p.title="掌上吾理";
        p.body=d.has_class()?"08:00 至 09:00　"+string(c.subject)+"　"+string(c.name)+"\n"+d.attendance():
            d.day%7>=5?"周末，今天没课。":"今天上午没课。";
        social();
        if (d.morning()) add("查看上课地点","place:lesson",string(c.name));
        if (d.weekly) add("本周早课","week","查看课表和空闲日");
        if (d.cal.meeting=="online") add("14:35　线上周会","messages",d.minute<720?"中午留意项目群消息":"查看项目群消息");
        else if (d.cal.meeting!="none") place(d.moved()?"teach4":"horse",d.moved()?"14:35　已改至":"14:35　");
        add("19:10　南湖图书馆","place:library",d.studied?"已自习":d.minute>=1350?"已闭馆":"查看地点");
        place("mall");
        place("dorm","回宿舍　");
        add("校车","board","南湖智园站、鉴湖站、西院站、东院站");
        auto next=weekly_course(d.day+1,d.seed);
        p.body+=free_morning(d.day+1)?"\n明早没课":"\n明早　"+string(next.subject)+"　"+string(next.name);
        if (!d.ledger.purchases.empty()) p.body+="\n"+d.ledger.summary();
        add("查看消息","messages");
        if (!d.quiet_route && !d.goal().empty()) trip("停止导航，自由骑行","free");
        if (d.delivering) {
            trip("继续送饭到鉴湖站","food");
            add("告诉室友今天送不了","cancel-food");
        }
        if (!d.event.empty()) {
            trip("导航到当前活动","activity");
            add("退出当前活动","cancel-event");
        }
        if (d.quiet_route && d.morning()) trip("导航到上课地点","lesson");
        if (int at=d.rest_until()) trip("休息到 "+clock(at),"rest");
        trip(d.minute<1380?"休息到 23:00":"查看今日小结","sleep");
    } else if (view=="messages") {
        p.phone.app=HandsetContent::Inbox;
        p.title="消息";
        std::vector<string> threads;
        for (auto it=d.timeline.entries().rbegin();it!=d.timeline.entries().rend();++it) {
            auto msg=describe(d,*it);
            if (std::find(threads.begin(),threads.end(),msg.title)!=threads.end()) continue;
            threads.push_back(msg.title);
            int count=0;
            for (auto& m : d.timeline.entries()) if (!m.read && describe(d,m).title==msg.title) ++count;
            add(msg.title,"chat:"+msg.title,message_preview(msg,*it));
            p.rows.back().stamp=clock(it->at);
            p.rows.back().badge=count;
        }
    } else if (view.starts_with("chat:")) {
        p.phone.app=HandsetContent::Chat;
        p.title=view.substr(5);
        if (p.title=="球友大齐") social();
        // Read top to bottom, but keep the newest actionable reply first.
        string previous;
        for (const auto& entry:d.timeline.entries()) {
            auto msg=describe(d,entry);
            if (msg.title!=p.title) continue;
            auto time=clock(entry.at);
            auto stamp=time;
            if (entry.status==Phase::Expired && entry.outcome==Outcome::None)
                stamp+=entry.id=="ride-invite"?"　邀约已结束":"　已过期";
            p.phone.bubbles.push_back({msg.body,stamp==previous?"":stamp,msg.mine});
            previous=stamp;
            for (const auto& [key,text]:msg.options)
                if (entry.reply==key) p.phone.bubbles.push_back({text,{},true});
            if (!msg.follow.empty()) p.phone.bubbles.push_back({msg.follow});
        }
        for (const auto& b:p.phone.bubbles) {
            if (!b.stamp.empty()) p.body+=(p.body.empty()?"":"\n\n")+b.stamp;
            p.body+=b.mine?"\n我　":"\n";
            p.body+=b.text;
        }
        for (auto it=d.timeline.entries().rbegin();it!=d.timeline.entries().rend();++it) {
            const auto msg=describe(d,*it);
            if (msg.title!=p.title) continue;
            if (it->pending()) for (const auto& [key,text]:msg.options)
                add(text,"reply:"+it->id+":"+key,"回复 "+clock(it->at)+" 的消息");
            if (!msg.place.empty()) add("查看地点","place:"+msg.place,name(d,msg.place));
        }
        add("返回消息","back");
    } else if (view.starts_with("place:")) {
        p.phone.app=HandsetContent::Place;
        auto id=view.substr(6);
        p.title=name(d,id);
        auto pos=d.location(id);
        p.body="距你 "+to_string(int(std::ceil(distance(pos,d.pos))))+" 米";
        if (id=="lesson") p.body+="\n"+d.attendance()+"，到门口停稳。";
        if (id=="horse" && d.moved()) p.body+="\n周会改到东院教四楼。";
        add("在地图上查看","map");
        if ((id=="lesson" && d.morning()) || (id=="horse" && !d.moved()) || id=="mall" || id=="dorm" ||
            (id=="library" && !d.studied && d.minute<1350) || (id=="teach4" && d.moved()))
            trip("导航",id,p.title);
        add("返回","back");
    } else if (view.starts_with("confirm:")) {
        p.phone.app=HandsetContent::Confirm;
        p.title="确认安排";
        auto action=view.substr(8);
        if (action=="restart") p.body="今天的进度和消费记录会被清除。";
        else {
            if (action=="trip:free") p.body="停止导航后，已经答应的事仍然有效。";
            if (action=="cancel-food") p.body="这次就不送了？";
            if (action=="cancel-event") p.body="退出后今天不能再参加这次活动。";
            if ((action=="trip:sleep" || action=="trip:rest") && (d.delivering || !d.event.empty()))
                p.body="休息会结束还没完成的送餐和路上活动。";
            if (action=="trip:rest") p.body+="时间将推进到 "+clock(d.rest_until())+"。";
            if (action=="trip:sleep") p.body+="休息到 23:00，查看今日小结。";
        }
        add("确认","yes");
        add("取消","back");
    } else if (view=="scene") {
        const auto& scene=d.scene;
        if (scene=="summary") {
            p.phone.app=HandsetContent::Recap;
            p.title="今日小结";
            p.body=d.summary();
            add("进入明天","next");
            add("继续骑行","resume");
        } else if (scene=="study") {
            p.title="南湖图书馆";
            p.body=scene_line(d,scene).text;
            if (!d.studied) for (int end : study_options(d.minute))
                add("自习到 "+clock(end),"until:"+to_string(end),to_string(end-std::max(1150,int(std::ceil(d.minute))))+" 分钟");
            add("继续骑行","resume");
        } else if (scene=="sleep") {
            p.title="智园宿舍";
            p.body=scene_line(d,scene).text;
            add("休息到 23:00","sleep");
            add("继续骑行","resume");
        } else if (scene=="game" || scene=="again") {
            bool again=scene=="again";
            p.title=again?"群消息又响了":"滴蜡DX";
            p.body=scene_line(d,scene).text;
            add(again?"再玩一局":"打一局",again?"replay":"arcade",again?"74 分钟":"39 分钟");
            if (again) trip("现在就回去","dorm");
            if (d.can_study()) trip("去图书馆","library");
            add("先去别处逛逛","resume");
        } else {
            if (auto e=find(roadside,d.report); scene=="report" && e) {
                p.title=e->title;
                p.body=road_report(d,*e,last(d.done,d.report)==d.day);
            } else {
                auto line=scene_line(d,scene);
                p.title=line.title;
                if (scene=="quiet") p.body="学了 "+to_string(d.studied)+" 分钟。\n";
                p.body+=line.text;
            }
            add("知道了","resume");
        }
    }
    return p;
}

JourneyPage Phone::page(string_view map,double speed,double travel) const {
    state_->campus=map;
    state_->current=state_->page(speed,travel);
    return state_->current;
}
std::optional<Vec3> Phone::preview() const {
    auto& page=state_->pages.back();
    if (!active() || !page.starts_with("place:")) return {};
    return state_->day().location(page.substr(6));
}

string Phone::Impl::select(string id) {
    bool confirmed=id=="yes" && pages.back().starts_with("confirm:");
    if (confirmed) {
        id=pages.back().substr(8);
        pages.pop_back();
    }
    if (id=="map" || id=="venues" || id=="whut" || id=="board") return id;
    if (id=="start" || id=="trial") {
        profile=id=="trial";
        running=true;
        if (day().day<0) day().begin(0,std::random_device{}());
        day().meter=-1;
        return "start";
    }
    auto& d=day();
    if (id=="exit") { running=false; return "exit"; }
    if (id.starts_with("chat:")) {
        d.timeline.mark_read([&](const auto& m){return describe(d,m).title==id.substr(5);});
    }
    if (!confirmed && (id=="restart" || id=="cancel-food" || id=="cancel-event" ||
        id=="trip:free" || id=="trip:rest" || (id=="trip:sleep" && d.minute<1380))) {
        push("confirm:"+id);
        return {};
    }
    if (id=="restart" || id=="next") {
        d.begin(d.day+(id=="next"),d.seed);
        return "start";
    }
    if (id.starts_with("reply:")) {
        auto split=id.find(':',6);
        if (split==string::npos || !d.answer(id.substr(6,split-6),id.substr(split+1))) return {};
        return show()?"":"close";
    }
    if (id=="greet") {
        if (d.greet()) show();
        return {};
    }
    if (id=="withdraw") { d.withdraw(); return {}; }
    if (id=="cancel-food") { d.cancel_food(); return {}; }
    if (id=="cancel-event") { d.cancel_event(); return {}; }
    if (id.starts_with("trip:") || id=="sleep") {
        auto task=id=="sleep"?id:id.substr(5);
        if (task=="rest" || task=="sleep") { d.cancel_food(); d.cancel_event(); }
        if (task=="outing" && !d.can_find_friend()) return {};
        const bool resume_outing=task=="rest" && d.task=="outing";
        if ((task=="food" && !d.delivering) || (task=="activity" && d.event.empty())) return {};
        d.depart();
        if (task=="sleep") { d.minute=std::max(d.minute,1380.); d.scene="summary"; }
        else if (task=="rest") {
            if (int at=d.rest_until()) d.minute=at;
            if (resume_outing) d.task="outing";
        }
        else if (task=="free") d.quiet_route=true;
        else if (task!="activity") d.task=task;
        d.agenda();
        return show()?"":"close";
    }
    if (id=="arcade" || id=="replay") {
        d.scene=id=="replay"?"replay":"arcade";
        return id;
    }
    if (id.starts_with("until:")) {
        int end=std::stoi(id.substr(6));
        d.studied=end-std::max(1150,int(std::ceil(d.minute)));
        d.minute=end;
        d.scene="quiet";
        d.timeline.finish("library",Outcome::Completed);
        d.agenda();
        return {};
    }
    if (id=="resume") { d.scene.clear(); return "close"; }
    push(id);
    return {};
}

string Phone::select(string_view id) {
    // The preview and the inbox are separate hit targets. Opening the former
    // follows the same thread action and Back still leads to the inbox.
    if (id=="notification" && active() && home() && !state_->current.phone.sender.empty()) {
        auto sender=state_->current.phone.sender;
        state_->current={};
        state_->push("messages");
        return state_->select("chat:"+sender);
    }
    auto& rows=state_->current.rows;
    if (std::none_of(rows.begin(),rows.end(),[&](auto& r){return r.enabled && r.id==id;})) return {};
    string key(id);
    state_->current={};
    if (key=="back") return back();
    return state_->select(key);
}
string Phone::back() {
    state_->current={};
    if (state_->pages.size()>1) { state_->pages.pop_back(); return {}; }
    if (state_->pages.back()=="scene") state_->day().scene.clear();
    return "close";
}
} // namespace forzero

namespace forzero {
bool Phone::save(const string& path) const {
    namespace fs=std::filesystem;
    try {
        auto root=JsonValue::make_object({{"schema",JsonValue::make_string("forzero-whut-4")},
            {"personal",state_->days[0].json()},{"preview",state_->days[1].json()}});
        auto folder=fs::path(path).parent_path();
        if (!folder.empty()) fs::create_directories(folder);
        string temp=path+".tmp";
        std::ofstream file(temp,std::ios::binary|std::ios::trunc);
        if (!file) return false;
        file<<to_json_string(root)<<'\n';
        file.close();
        if (!file) return false;
        fs::rename(temp,path);
        return true;
    } catch (const std::exception&) { return false; }
}
bool Phone::load(const string& path) {
    try {
        auto root=parse_json_file(path);
        if (root.at("schema").as_string()!="forzero-whut-4") return false;
        auto loaded=std::make_unique<Impl>();
        loaded->days[0].load(root.at("personal"));
        loaded->days[1].load(root.at("preview"));
        state_=std::move(loaded);
        return true;
    } catch (const std::exception&) { return false; }
}
} // namespace forzero
