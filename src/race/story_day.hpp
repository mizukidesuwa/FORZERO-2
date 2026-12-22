#pragma once

#include "race/story_calendar.hpp"
#include "race/venues.hpp"
#include "world/roadside.hpp"

namespace forzero::school {
inline double distance(Vec3 a, Vec3 b) { return std::hypot(a.x-b.x,a.z-b.z); }
inline Vec3 drop_off() {
    for (const auto& s : roadside_landmarks("whut","whut-1"))
        if (s.id=="jianhu") return {s.x,s.y,s.z};
    throw std::logic_error("Missing WHUT delivery landmark");
}
inline string clock(double t) {
    auto two = [](int n){ return (n<10 ? "0" : "") + to_string(n); };
    return two(int(t)/60)+":"+two(int(t)%60);
}
struct Letter {
    string id;
    double at, expires;
    bool read = false;
    string status = {}, reply = {};
};
struct Inbox {
    string id;
    int draw = 0;
    double at = 0, meters = 0, ready = 0, next = 0;
    bool answered = false;
};
struct Day {
    int day = -1;
    uint32_t seed = 0;
    Dates done, skipped, history, decisions;
    Calendar cal;
    VenueLedger ledger;
    std::vector<Letter> mail;
    Inbox box;
    string task, event, scene, report;
    Vec3 pos;
    double heading = 0, minute = 0, elapsed = 0, hold = 0, food_left = 0, started = 0;
    double meter = -1, last_alert = -100, road_speed = 0;
    int studied = 0;
    bool late = false, over = false, boarded = false, via = false, aboard = false;
    bool played = false, replay = false, visiting = false;
    int bus_from = -1, bus_to = -1;
    double bus_elapsed = 0;

    string date() const {
        constexpr const char* days[]{"一","二","三","四","五","六","日"};
        return "第 "+to_string(day/7+1)+" 周　周"+days[day%7]+"　"+clock(minute);
    }
    bool attended() const { return last(done,"class")==day; }
    bool cancelled() const { return cal.cancelled && (attended() || minute >= 480); }
    bool morning() const { return !attended() && !cancelled() && minute<540; }
    bool absent() const { return !attended() && !cancelled() && minute>=540; }
    bool roll() const { return morning() && minute<=485+1e-13; }
    bool can_study() const { return !studied && !study_options(minute).empty(); }
    string attendance() const {
        if (cancelled()) return "停课";
        if (attended()) return late ? "迟到签到" : "已到课";
        if (absent()) return "缺勤";
        if (!roll()) return "已迟到，09:00 下课";
        return "08:05 点名截止，还剩 "+clock(std::max(0.,std::ceil((485-minute)*210/9-1e-8)));
    }
    bool moved() const { return cal.meeting=="move" && minute>=720; }
    int rest_until() const {
        for (int t : {540,708,720,875,1030,1150,1260,1377}) if (t>minute) return t;
        return 0;
    }
    const Letter* letter(string_view id) const {
        for (const auto& row : mail) if (row.id==id) return &row;
        return nullptr;
    }
    string reply(string_view id) const {
        const auto* m = letter(id);
        return m ? m->reply : "";
    }
    void conclude(string_view id, string status) {
        for (auto& row : mail) if (row.id==id) row.status=status;
    }
    void prepare() {
        cal.prepare(day,seed,day>0 && last(decisions,"life-alarm")==day-1 && last(done,"life-alarm")==day-1,history);
    }
    void begin(int index, uint32_t key) {
        auto retain = [index](Dates& entries) {
            std::erase_if(entries,[index](auto& row){return row.second>=index;});
            return std::move(entries);
        };
        Day fresh;
        fresh.day=index;
        fresh.seed=key;
        fresh.done=retain(done);
        fresh.skipped=retain(skipped);
        fresh.history=retain(history);
        fresh.decisions=retain(decisions);
        *this=std::move(fresh);
        prepare();
        minute=cal.lesson.start;
        pos=point("dorm");
        Vec3 nh=point("nh");
        heading=std::atan2(nh.z-pos.z,nh.x-pos.x);
        agenda();
    }
    double range(string_view id) const { return distance(pos,point(id)); }
    double nearby(string_view id) const { return std::min(range(id),distance(pos,point(id,false))); }
    const Road* mission() const { return event.empty()?nullptr:find(roadside,event); }
    string_view goal() const {
        if (auto* e=mission()) {
            if (e->mode=="shuttle" && !boarded) return e->origin;
            if (!e->via.empty() && !via) return e->via;
            return e->target;
        }
        if (task=="food") return "jianhu";
        if (task=="lesson" || task.empty()) return (task=="lesson"?morning():roll())?cal.lesson.node:"";
        return task;
    }
    Vec3 location(string_view id) const {
        return id=="jianhu" ? drop_off() : point(id=="lesson"?cal.lesson.node:id);
    }
    Vec3 destination() const { return location(goal()); }
    void depart(string next = {}) {
        if (!event.empty()) {
            skipped[event]=day;
            conclude(event,"已取消");
            event.clear();
        }
        if (task=="food") conclude("lunch","已取消");
        task=next;
        scene.clear();
        hold=0;
        if (task=="food") {
            Vec3 p=destination();
            double cruise=std::max(3.6,road_speed*.65);
            food_left=std::ceil(std::max(18.,distance(pos,p)/cruise*1.75+std::max(0.,p.y-pos.y)*.55+12));
        }
    }
    bool available(const Road& e) const {
        auto id=e.id;
        int prior=last(done,id), prev=last(done,e.prev);
        if (!event.empty() || minute>=1380 || last(skipped,id)==day || day-prior<2) return false;
        if (!e.prev.empty() && (day-prev>5 || prev<=prior)) return false;
        if (e.prev.empty() && day-prior<=5) {
            for (auto& row : roadside) if (row.prev==id && last(done,row.id)<prior) return false;
        }
        if (e.mode=="rare") return cal.hidden && minute>=1140;
        if (e.mode=="rain") return cal.rain;
        if (e.mode=="friend") return minute<690 && day>last(done,"favour") && day-last(done,"favour")<=5;
        if (e.mode=="night") return minute>=1140;
        if (e.mode=="missed") return absent();
        if (id=="roll0") return minute<485 && morning();
        if (id=="bus0") return minute<1130;
        if (id=="sport0" || id=="peak0") return minute<1170;
        if (id=="paper0") return minute<1080;
        if (id=="study0") return minute>=810;
        if (id=="lunch0") return minute>=660 && minute<810;
        if (id=="meeting0") return minute>=810 && minute<1140 && cal.meeting!="none";
        return true;
    }

    void post(string id, double at, double until=0) {
        if (minute<at || letter(id)) return;
        mail.push_back({id,at,until,false,until?"待回复":""});
        last_alert=elapsed;
    }
    void agenda() {
        post("attendance",cal.lesson.start);
        post("seat",cal.lesson.start,540);
        if (day && last(done,"favour")==day-1) post("friend0",cal.lesson.start,690);
        if (cancelled()) post("cancelled",480);
        if (!morning() && event=="roll0") {
            skipped[event]=day;
            conclude(event,"未完成");
            event.clear();
        }
        if (absent() && !letter("absence") && !letter("missed0")) {
            if (available(*find(roadside,"missed0"))) post("missed0",540,1377);
            else if (event.empty()) post("absence",540);
        }
        post("lunch",708,810);
        if (cal.meeting!="none") post("notice",720,1020);
        if (!studied && minute<1350) post("library",1150,1350);
        if (played) post("arcade",minute);
        if (replay) post("encore",minute);
        if (minute>=540) {
            for (auto& [id,d] : decisions) if (d==day-1) post("next-"+id,540);
            for (const auto& slot : cal.plan) {
                if (minute>=slot.at && minute<slot.until && event.empty() && box.id.empty() && !letter(slot.id)) {
                    post(slot.id,slot.at,slot.until);
                    history[slot.id]=day;
                }
            }
        }
        for (auto& m : mail) {
            if (m.status=="待回复" && (minute>=m.expires || minute>=1380 ||
                (m.id=="seat" && !morning()) || (m.id=="roll0" && !roll()) ||
                (m.id=="library" && studied) || (m.id=="missed0" && !absent()))) m.status="已过期";
        }
    }

    void messages(double moved_m) {
        if (!box.id.empty()) {
            auto* e=find(roadside,box.id);
            auto* row=letter(box.id);
            if (!e || !row || !event.empty() || minute>=1380 || elapsed-box.at>=(box.answered?6:48) ||
                minute>=row->expires || nearby(e->origin)>380 ||
                (e->mode.empty()?minute>=e->to:!available(*e))) {
                if (row && row->status=="待回复") conclude(box.id,"已过期");
                box.id.clear();
            }
            return;
        }
        if (!event.empty() || minute>=1380 || moved_m<=0) return;
        box.meters+=moved_m;
        if (box.meters<(box.next?box.next:48+seed%40) || elapsed<box.ready) return;
        auto rng=Random::stream(seed,day,box.draw++,unsigned(minute/60));
        box.meters=0;
        box.next=122+rng()*90;
        std::vector<const Road*> events,chats,special;
        int count=0;
        for (auto& m : mail) if (auto* e=find(roadside,m.id); e && !e->mode.empty()) ++count;
        for (auto& e : roadside) {
            if (letter(e.id) || nearby(e.origin)>190) continue;
            if (e.mode.empty()) {
                if (minute>=e.from && minute<e.to) chats.push_back(&e);
            } else if (count<cal.road_limit && available(e) && (e.mode=="stay" || nearby(e.target)>10))
                events.push_back(&e);
        }
        std::stable_sort(events.begin(),events.end(),[&](auto a,auto b) {
            if (a->prev.empty()!=b->prev.empty()) return !a->prev.empty();
            return nearby(a->origin)<nearby(b->origin);
        });
        for (auto e : events) if (e->mode=="rare" || !e->prev.empty() || e->mode=="friend") special.push_back(e);
        if (rng()>=(special.empty()?.61:.89)) return;
        auto& pool=!special.empty()?special:!chats.empty() && (events.empty() || rng()<.34)?chats:events;
        if (pool.empty()) return;
        box.id=pool[size_t(rng()*pool.size())]->id;
        box.at=elapsed;
        box.answered=false;
        box.ready=elapsed+70;
        box.next=310;
        post(box.id,minute,minute+25);
    }
    double seconds_left(const Road& e) const {
        return std::ceil(distance(point(e.target,false),point(e.origin,false))/6.2+14)-elapsed+started;
    }
    bool step(double dt, double speed, double travel, bool bus);
    string summary() const;
    JsonValue json() const;
    void load(const JsonValue& value);
};
} // namespace forzero::school
