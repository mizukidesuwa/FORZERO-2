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

bool Day::step(double dt, double speed, double travel, bool bus) {
    if (!scene.empty()) return true;
    elapsed += dt;
    minute = advance(minute,dt,attended());
    agenda();
    const Road* e = mission();
    double moved_m = meter<0 ? 0 : std::max(0.,travel-meter);
    meter = travel;
    if (task=="food") food_left=std::max(0.,food_left-dt);
    if (bus) {
        aboard=true;
        if (e && (e->mode=="slow" || e->mode=="sprint")) over=true;
        return false;
    }
    if (aboard) {
        if (e && e->mode=="shuttle") boarded=range(e->target)<=22;
        aboard=false;
        moved_m=0;
    }
    if (task=="food") {
        const auto dest=destination();
        const bool arrived=distance(pos,dest)<=7.8 && std::abs(pos.y-dest.y)<3;
        if (arrived || food_left<=0) {
            if (arrived) done["favour"]=day;
            conclude("lunch",arrived?"已完成":"未完成");
            task.clear();
            scene=arrived?"thanks":"cold";
        }
        return !scene.empty();
    }
    if (task=="lesson" && !morning()) depart();
    if (e && e->mode=="slow" && speed>6.5) over=true;
    if (e && !e->via.empty() && range(e->via)<10) via=true;
    auto dest=goal();
    double gap=dest.empty()?INFINITY:range(dest);
    if (!e && (task.empty() || task=="mall" || task=="library")) messages(gap>17?moved_m:0);
    const bool at_mall=!e && (task=="mall" || (!visiting && minute<1380)) && range("mall")<=6 && speed<=1.15;
    const bool late_arrival=!e && task.empty() && dest.empty() && morning() && range(cal.lesson.node)<=10;
    const bool waiting=e && ((e->mode=="shuttle" && !boarded) || (!e->via.empty() && !via));
    const bool stopped=!waiting && speed<=1.15 && (gap<=10 || late_arrival || (e && e->target=="canteen" && nearby("canteen")<=10));
    hold=(at_mall || stopped)?hold+dt:0;
    if (at_mall && hold>=.65) {
        visiting=true;
        scene="game";
    } else if (e) {
        bool missed=e->mode=="sprint" && seconds_left(*e)<0;
        if ((missed && speed<=1.15) || hold>=(e->mode=="stay"?4.:.65)) {
            bool ok=!over && !missed;
            (ok?done:skipped)[event]=day;
            conclude(event,ok?"已完成":"未完成");
            report=event;
            event.clear();
            scene="report";
        }
    } else if (stopped && hold>=.65) {
        if ((task.empty() || task=="lesson") && morning()) {
            late=!roll();
            done["class"]=day;
            conclude("seat",late?"未完成":"已完成");
            scene=cal.cancelled?"closed":late?"late":"here";
        } else if (task=="horse" && moved()) scene="changed";
        else if (task=="horse" || task=="teach4") {
            if (minute<875) return false;
            conclude("notice","已完成");
            scene=cal.meeting=="cancel"?"cancel":"minutes";
        } else if (task=="library") scene="study";
        else if (task=="dorm") scene=minute<1380?"sleep":"summary";
        else if (task=="mall" && !at_mall) depart();
    }
    if (!scene.empty()) {
        hold=0;
        task.clear();
        agenda();
    }
    return !scene.empty();
}

string Day::summary() const {
    string s=cal.cancelled?"早八停课了。":!attended()?
        (last(done,"missed0")==day?"早八缺勤，同桌把笔记发来了。":"早八缺勤。"):
        late?"早八迟到了，进门时全班都抬了头。":"早八点名，答了声“到”。";
    if (!reply("notice").empty()) s+=reply("notice")=="decline"?"周会请了假。":
        cal.meeting=="online"?"线上周会只说了三个字。":cal.meeting=="cancel"?"白跑了一趟飞马广场。":"开了一次关于减少周会的周会。";
    if (played) s+=replay?"\n打了三次“最后一把”。":"\n这次真的只打了一把。";
    if (studied) s+="\n在图书馆学了 "+to_string(studied)+" 分钟。";
    if (last(done,"favour")==day) s+="\n室友把你的衣服收好了。";
    else if (reply("lunch")=="no") s+="\n下楼的室友给你留了杯豆浆。";
    if (!ledger.purchases.empty()) s+="\n"+ledger.summary();
    return s+"\n23:00 宿舍断电";
}

struct Message {
    string title, body, place;
    std::vector<std::pair<string,string>> options;
    string follow;
    void option(string id,string_view text) { options.emplace_back(id,text); }
};

Message describe(const Day& d, const Letter& row) {
    auto& id=row.id;
    Message m;
    m.title="室友阿哲";
    auto& c=d.cal.lesson;
    if (id=="attendance") {
        m.title="班群";
        if (!d.cal.previous.empty()) m.body="临时换地点，不去"+d.cal.previous+"了。\n";
        m.body+="早八上"+string(c.subject)+"，在"+string(c.name)+"，08:05 点完名，09:00 下课。";
        if (d.morning()) m.place="lesson";
    } else if (id=="seat") {
        m.body=d.cal.early?"你醒了敲下我床板啊，说好今天早起三分钟的":
            c.id=="track" || c.id=="badminton"?"你到哪了？老师在整队了。":"你到哪了？我给你留了个靠过道的位置。\n老师也站过道上。";
        if (d.morning()) m.place="lesson";
        m.option("ok","在路上了");
        m.option("no","不用留了");
    } else if (id=="cancelled" || id=="absence") {
        m.title="班群";
        m.body=id=="absence"?"课代表说，没来的看下群文件，作业在最后一页。":"课代表说，刚接到通知，今天早八停课。已经到的直接回去吧。";
    } else if (id=="lunch") {
        m.body="帮我带份热干面到鉴湖站行不\n酱另放 上次到手已经能拿筷子整个挑起来了";
        m.place="jianhu";
        m.option("yes","帮带一份热干面");
        m.option("no","今天带不了啊");
    } else if (id=="notice") {
        m.title="项目群";
        bool online=d.cal.meeting=="online";
        m.body=online?"会议室满了，今天线上开。链接在上周那个群里。":d.moved()?"下午改到东院教四楼了，鉴湖站能坐校车过去。":"下午飞马广场见，聊聊以后怎么少开点会。";
        if (!online) m.place=d.moved()?"teach4":"horse";
        m.option("join",online?"点开会议链接":d.moved()?"改去东院教四楼":"赶去飞马广场");
        m.option("decline","发请假消息");
    } else if (id=="library") {
        m.body=last(d.done,"favour")==d.day?"给你留了个靠窗的位子。":"来图书馆吗？";
        m.body+="\n今晚真得学了\n\n佰港城现在几个人你知道吗";
        m.place="library";
        if (d.can_study() || row.reply=="study") m.option("study","去图书馆自习");
        m.option("mall","绕去维佳佰港城");
        m.option("back","现在就回去");
    } else if (id=="arcade" || id=="encore") {
        m.title="宿舍群";
        m.body=find(lines,id=="arcade"?"unread":"last")->text;
    } else if (auto* e=find(roadside,id)) {
        m.title=id=="missed0"?"班群":e->sender;
        m.body=string(e->title)+"\n"+string(e->body);
        if (!e->rule.empty()) m.body+="\n"+string(e->rule);
        m.option("yes",e->answer);
        if (e->follow.empty()) m.option("no","今天走不开");
        else if (row.reply=="yes") m.follow=e->follow;
        if (id=="friend0") m.place="canteen";
    } else if (auto* small=find(talk,id)) {
        m.title=small->name;
        m.body=small->body;
        m.option("reply",small->a);
        if (!row.reply.empty()) m.follow=small->b;
    } else if (auto* item=find(life,id.starts_with("next-")?id.substr(5):id)) {
        m.title=item->name;
        if (id.starts_with("next-")) {
            bool first=last(d.done,item->id)==d.day-1;
            m.body=first?item->next_a:item->next_b;
            if (first) m.place=item->id=="life-ring"?"mall":item->id=="life-notescan"?"library":item->id=="life-lineup"?"trackE":"";
        } else {
            m.body=item->body;
            m.option("a",item->a);
            m.option("b",item->b);
        }
    }
    return m;
}
string name(const Day& d,string_view id) {
    if (id=="lesson") return string(d.cal.lesson.name);
    if (id=="horse") return "飞马广场";
    if (id=="teach4") return "东院教四楼";
    if (id=="library") return "南湖图书馆";
    if (id=="mall") return "佰港城入口";
    if (id=="dorm") return "智园宿舍";
    if (id=="canteen") return "食堂";
    if (id=="trackE") return "西院运动场";
    return "鉴湖站";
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
    string answer(string key);
};

Phone::Phone() : state_(std::make_unique<Impl>()) {}
Phone::~Phone() = default;
Phone::Phone(Phone&&) noexcept = default;
Phone& Phone::operator=(Phone&&) noexcept = default;
bool Phone::active() const { return state_->running; }
bool Phone::rain() const { return active() && state_->day().cal.rain; }
int Phone::minute() const { return active()?int(state_->day().minute):-1; }
Vec3 Phone::position() const { return state_->day().pos; }
double Phone::heading() const { return state_->day().heading; }
double& Phone::game_minute() { return state_->day().minute; }
VenueLedger* Phone::ledger() { return active()?&state_->day().ledger:nullptr; }
void Phone::open(bool story) { state_->pages={story?"story":"home"}; state_->current={}; }
bool Phone::dialogue() const { return state_->pages.back()=="scene"; }
bool Phone::home() const { return state_->pages.back()=="home"; }
bool Phone::story_home() const { return state_->pages.back()=="story"; }
void Phone::suspend() { state_->running=false; open(); }
int Phone::unread() const {
    int n=0;
    if (active()) for (auto& m : state_->day().mail) if (!m.read) ++n;
    return n;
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
    if (auto e=d.mission()) {
        s+=string(e->title)+"　"+string(e->rule);
        if (e->mode=="sprint") s+=" "+clock(std::max(0.,d.seconds_left(*e)));
        if (d.over) s+="　未达标";
    } else if (d.task=="food") s+="送午饭到鉴湖站　"+clock(std::ceil(d.food_left));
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
        for (auto it=d.mail.rbegin();it!=d.mail.rend();++it) if (!it->read) {
            auto msg=describe(d,*it);
            return msg.title+"　"+msg.body.substr(0,msg.body.find('\n'));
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
bool Phone::venue(VenueAction action) {
    if (!active()) return false;
    auto& d=state_->day();
    if (d.scene=="arcade" || d.scene=="replay") {
        if (action==VenueAction::Stay) return false;
        if (action==VenueAction::Close) d.scene=d.scene=="replay"?"again":"";
    }
    if (action==VenueAction::Sleep) {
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
    auto stats=decimal(std::abs(speed)*3.6,1)+" 千米每小时　"+decimal(travel/1000,2)+" 公里";
    p.subtitle=running?d.date():"自由骑行";
    if (view=="home") {
        p.format=JourneyPage::Home;
        p.title="手机";
        add("骑行仪表","ride",stats);
        if (running) {
            int n=0;
            for (auto& m : d.mail) if (!m.read) ++n;
            add("消息","messages",n?to_string(n)+" 条未读":"全部已读");
            add("掌上吾理","schedule","课表和今日安排");
        }
        if (campus=="whut" || campus=="yuehai" || campus=="bloomsbury") add("地点与消费","venues");
        add("地图","map");
        add("剧情","story",running?"武理的一天":"选择作品");
    } else if (view=="ride") {
        p.title="骑行仪表";
        p.body="车速　"+decimal(std::abs(speed)*3.6,1)+" 千米每小时\n本程里程　"+decimal(travel/1000,2)+" 公里";
        add("返回手机","back");
    } else if (view=="story") {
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
    } else if (view=="schedule") {
        auto& c=d.cal.lesson;
        p.title="掌上吾理";
        p.body="08:00 至 09:00　"+string(c.subject)+"　"+string(c.name)+"\n"+d.attendance();
        if (d.morning()) add("查看上课地点","place:lesson",string(c.name));
        if (d.cal.meeting=="online") add("14:35　线上周会","messages",d.minute<720?"中午留意项目群消息":"查看项目群消息");
        else if (d.cal.meeting!="none") place(d.moved()?"teach4":"horse",d.moved()?"14:35　已改至":"14:35　");
        add("19:10　南湖图书馆","place:library",d.studied?"已自习":d.minute>=1350?"已闭馆":"查看地点");
        place("mall");
        place("dorm","23:00　断电　");
        add("校车","board","南湖智园站、鉴湖站、西院站、东院站");
        auto next=course(d.day+1,d.seed);
        p.body+="\n明早　"+string(next.subject)+"　"+string(next.name);
        if (!d.ledger.purchases.empty()) p.body+="\n"+d.ledger.summary();
        add("查看消息","messages");
        if (!d.task.empty() || !d.event.empty()) trip("结束行程，自由骑行","free");
        if (int at=d.rest_until()) trip("休息到 "+clock(at),"rest");
        trip(d.minute<1380?"休息到 23:00":"查看今日小结","sleep");
    } else if (view=="messages") {
        p.title="消息";
        std::vector<string> threads;
        for (auto it=d.mail.rbegin();it!=d.mail.rend();++it) {
            auto msg=describe(d,*it);
            if (std::find(threads.begin(),threads.end(),msg.title)!=threads.end()) continue;
            threads.push_back(msg.title);
            int count=0;
            for (auto& m : d.mail) if (!m.read && describe(d,m).title==msg.title) ++count;
            add(msg.title+(count?"　"+to_string(count)+" 条未读":""),"chat:"+msg.title,
                clock(it->at)+"　"+msg.body.substr(0,msg.body.find('\n')));
        }
    } else if (view.starts_with("chat:")) {
        p.title=view.substr(5);
        for (auto it=d.mail.rbegin();it!=d.mail.rend();++it) {
            auto msg=describe(d,*it);
            if (msg.title!=p.title) continue;
            auto time=clock(it->at);
            if (!p.body.empty()) p.body+="\n\n";
            p.body+=time+"　"+it->status+"\n"+msg.body;
            for (auto& [key,text] : msg.options) {
                if (it->reply==key) p.body+="\n我　"+text;
                if (it->status=="待回复") add(text,"reply:"+it->id+":"+key,"回复 "+time+" 的消息");
            }
            if (!msg.follow.empty()) p.body+="\n"+msg.follow;
            if (!msg.place.empty()) add("查看地点","place:"+msg.place,name(d,msg.place));
        }
        add("返回消息","back");
    } else if (view.starts_with("place:")) {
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
        p.title="确认安排";
        auto action=view.substr(8);
        if (action=="restart") p.body="今天的进度和消费记录会被清除。";
        else {
            if (d.task=="food") p.body="改道将取消送餐。";
            else if (!d.task.empty() || !d.event.empty()) p.body="改道会中断当前行程。";
            if (action=="trip:rest") p.body+="时间将推进到 "+clock(d.rest_until())+"。";
            if (action=="trip:sleep") p.body+="休息到 23:00，查看今日小结。";
        }
        add("确认","yes");
        add("取消","back");
    } else if (view=="scene") {
        auto& scene=d.scene;
        if (scene=="summary") {
            p.title="今日小结";
            p.body=d.summary();
            add("进入明天","next");
            add("继续骑行","resume");
        } else if (scene=="study") {
            p.title="南湖图书馆";
            p.body=d.studied?"今天已经自习过了。":d.minute<1110?"18:30 后可以来等座。":!d.can_study()?"快闭馆了，明天再来吧。":
                d.minute<1150?"先找个座位，等到 19:10 再学？":"学多久？今晚 22:30 闭馆。";
            if (!d.studied) for (int end : study_options(d.minute))
                add("自习到 "+clock(end),"until:"+to_string(end),to_string(end-std::max(1150,int(std::ceil(d.minute))))+" 分钟");
            add("继续骑行","resume");
        } else if (scene=="sleep") {
            p.title="智园宿舍";
            p.body="要休息到 23:00 吗？";
            add("休息到 23:00","sleep");
            add("继续骑行","resume");
        } else if (scene=="game" || scene=="again") {
            bool again=scene=="again";
            p.title=again?"群消息又响了":"滴蜡DX";
            p.body=again?(d.minute<1110?"阿哲，你说的就一把是指从开门打到关门吗":"阿哲　回来吗\n阿哲　我准备锁门了\n阿哲　你回个字也行"):
                last(d.done,"game")==d.day-1?"朋友一眼就认出那顶头盔。“昨天说的最后一把，今天还算数吗？”":"“你不是说今天不打吗？”\n“对啊，我在等你打。”";
            add(again?"真是最后一把":"就打一把",again?"replay":"arcade",again?"74 分钟":"39 分钟");
            if (again) trip("现在就回去","dorm");
            if (d.can_study()) trip(again?"去补晚自习":"今天要学习","library");
            add("先去别处逛逛","resume");
        } else {
            if (scene=="changed") { p.title="地点变更"; p.body="周会改到东院教四楼。"; }
            else if (auto e=find(roadside,d.report); scene=="report" && e) {
                p.title=e->title;
                p.body=last(d.done,d.report)==d.day?string(e->end):"未完成。"+string(e->rule);
            } else if (auto* line=find(lines,scene)) {
                p.title=line->title;
                if (scene=="quiet") p.body="学了 "+to_string(d.studied)+" 分钟。\n";
                p.body+=line->text;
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

string Phone::Impl::answer(string key) {
    auto& d=day();
    auto split=key.find(':');
    string id=key.substr(0,split), option=key.substr(split+1);
    d.agenda();
    for (auto& row : d.mail) {
        if (row.id!=id || row.status!="待回复") continue;
        auto msg=describe(d,row);
        if (std::none_of(msg.options.begin(),msg.options.end(),[&](auto& item){return item.first==option;})) return {};
        bool no=option=="no" || option=="decline";
        auto e=find(roadside,id);
        if (e && (e->mode.empty()?d.box.id!=id:!d.available(*e))) return {};
        row.read=true;
        row.reply=option;
        row.status=no?"已拒绝":"已接受";
        if (id=="seat" || find(talk,id)) return {};
        if (find(life,id)) {
            d.decisions[id]=d.day;
            if (option=="a") d.done[id]=d.day;
            return {};
        }
        if (e) {
            if (e->mode.empty()) { d.box.answered=true; d.box.at=d.elapsed; return {}; }
            if (d.box.id==id) d.box.id.clear();
            if (no) { d.skipped[id]=d.day; return {}; }
            d.depart();
            d.event=id;
            d.started=d.elapsed;
            d.via=d.over=d.boarded=false;
        } else if (id=="lunch") {
            d.depart(no?"":"food");
            if (no) d.scene="pass";
        } else if (id=="notice") {
            d.depart(msg.place);
            if (no || d.cal.meeting=="online") { d.task.clear(); d.scene=no?"leave":"online"; }
        } else if (id=="library") d.depart(option=="mall"?"mall":option=="back"?"dorm":"library");
        return show()?"":"close";
    }
    return {};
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
        for (auto& m : d.mail) if (describe(d,m).title==id.substr(5)) m.read=true;
    }
    bool change=id.starts_with("trip:") || id.starts_with("reply:lunch:") || id.starts_with("reply:notice:") || id.starts_with("reply:library:");
    if (id.starts_with("reply:") && id.ends_with(":yes")) {
        auto e=find(roadside,id.substr(6,id.size()-10));
        if (e && !e->mode.empty()) change=true;
    }
    if (!confirmed && (id=="restart" || (change && (!d.task.empty() || !d.event.empty())) ||
        id=="trip:rest" || (id=="trip:sleep" && d.minute<1380))) {
        push("confirm:"+id);
        return {};
    }
    if (id=="restart" || id=="next") {
        d.begin(d.day+(id=="next"),d.seed);
        return "start";
    }
    if (id.starts_with("reply:")) return answer(id.substr(6));
    if (id.starts_with("trip:") || id=="sleep") {
        auto task=id=="sleep"?id:id.substr(5);
        d.depart();
        if (task=="sleep") { d.minute=std::max(d.minute,1380.); d.scene="summary"; }
        else if (task=="rest") { if (int at=d.rest_until()) d.minute=at; }
        else if (task!="free") d.task=task;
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
        d.conclude("library","已完成");
        d.agenda();
        return {};
    }
    if (id=="resume") { d.depart(); return "close"; }
    push(id);
    return {};
}

string Phone::select(string_view id) {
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
    if (state_->pages.back()=="scene") state_->day().depart();
    return "close";
}
} // namespace forzero

namespace forzero::school {
using Json=JsonValue;
namespace {
Json dates(const Dates& values) {
    Json obj=Json::make_object();
    for (auto& [id,value] : values) obj.set(id,Json::make_number(value));
    return obj;
}
int integer(const Json& value,int low,int high) {
    double n=value.as_number();
    if (!(n>=low && n<=high && std::floor(n)==n)) throw std::runtime_error("Invalid story index");
    return int(n);
}
}

Json Day::json() const {
    if (day<0) return {};
    auto n=Json::make_number;
    auto b=Json::make_bool;
    auto s=Json::make_string;
    Json letters=Json::make_array();
    for (auto& m : mail) letters.arr_val.push_back(Json::make_object({
        {"id",s(m.id)},{"time",n(m.at)},{"expires",n(m.expires)},{"read",b(m.read)},
        {"status",s(m.status)},{"reply",s(m.reply)}
    }));
    return Json::make_object({
        {"day",n(day)},{"seed",n(seed)},{"done",dates(done)},{"skipped",dates(skipped)},
        {"history",dates(history)},{"decisions",dates(decisions)},{"purchases",ledger.json()},
        {"letters",letters},{"inbox",Json::make_object({{"id",s(box.id)},{"draw",n(box.draw)},
            {"at",n(box.at)},{"meters",n(box.meters)},{"next",n(box.next)},{"ready",n(box.ready)},
            {"answered",b(box.answered)}})},
        {"x",n(pos.x)},{"y",n(pos.y)},{"z",n(pos.z)},{"heading",n(heading)},
        {"minute",n(minute)},{"elapsed",n(elapsed)},{"started",n(started)},{"foodLeft",n(food_left)},
        {"busFrom",n(bus_from)},{"busTo",n(bus_to)},{"busElapsed",n(bus_elapsed)},
        {"task",s(task)},{"event",s(event)},{"report",s(report)},{"scene",s(scene)},
        {"studyMinutes",n(studied)},{"late",b(late)},{"boarded",b(boarded)},{"over",b(over)},
        {"via",b(via)},{"played",b(played)},{"replay",b(replay)},{"visited",b(visiting)}
    });
}
void Day::load(const Json& j) {
    if (j.is_null()) return;
    auto num=[&](string_view key,double min=0,double max=1e10) {
        double x=j.at(key).as_number();
        if (!(x>=min && x<=max)) throw std::runtime_error("Invalid story value");
        return x;
    };
    day=integer(j.at("day"),0,10000000);
    seed=uint32_t(num("seed",0,4294967295.));
    auto read=[&](Dates& values,string_view id) {
        for (auto& [key,data] : j.at(id).as_object()) values[key]=integer(data,0,day);
    };
    read(done,"done");
    read(skipped,"skipped");
    read(history,"history");
    read(decisions,"decisions");
    prepare();
    ledger.load(j.at("purchases"));
    for (auto& m : j.at("letters").as_array()) {
        Letter row{m.at("id").as_string(),m.at("time").as_number(),m.at("expires").as_number(),
            m.at("read").as_bool(),m.at("status").as_string(),m.at("reply").as_string()};
        if (mail.size()>=96 || letter(row.id) || row.at<0 || row.at>1411 || row.expires<0 ||
            row.expires>1500 || describe(*this,row).body.empty()) throw std::runtime_error("Invalid story mail");
        mail.push_back(std::move(row));
    }
    const auto& inbox=j.at("inbox");
    box={inbox.at("id").as_string(),integer(inbox.at("draw"),0,1000000000),
        inbox.at("at").as_number(),inbox.at("meters").as_number(),inbox.at("ready").as_number(),
        inbox.at("next").as_number(),inbox.at("answered").as_bool()};
    pos={num("x",-5000,5000),num("y",-500,500),num("z",-5000,5000)};
    heading=num("heading",-1e9,1e9);
    minute=num("minute",0,1411);
    elapsed=num("elapsed");
    started=num("started");
    food_left=num("foodLeft",0,10000);
    if (j.has("busFrom")) {
        bus_from=integer(j.at("busFrom"),-1,3);
        bus_to=integer(j.at("busTo"),-1,3);
        bus_elapsed=num("busElapsed",0,10000);
    }
    task=j.at("task").as_string();
    event=j.at("event").as_string();
    report=j.at("report").as_string();
    scene=j.at("scene").as_string();
    if ((!task.empty() && task!="food" && task!="lesson" && !find(places,task)) ||
        (!event.empty() && (!mission() || mission()->mode.empty())) ||
        (!box.id.empty() && (!letter(box.id) || !find(roadside,box.id)))) throw std::runtime_error("Invalid story task");
    if (scene=="replay") scene="again";
    if (scene=="arcade") scene="game";
    studied=integer(j.at("studyMinutes"),0,240);
    late=j.at("late").as_bool();
    boarded=j.at("boarded").as_bool();
    over=j.at("over").as_bool();
    via=j.at("via").as_bool();
    played=j.at("played").as_bool();
    replay=j.at("replay").as_bool();
    visiting=j.at("visited").as_bool();
    agenda();
}
} // namespace forzero::school

namespace forzero {
bool Phone::save(const string& path) const {
    namespace fs=std::filesystem;
    try {
        auto root=Json::make_object({{"schema",Json::make_string("forzero-whut-4")},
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
