#pragma once

#include "career/runtime.hpp"
#include "core/math.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace forzero::school {
using std::string;
using std::string_view;
using std::to_string;
using Dates = std::map<string,int,std::less<>>;
struct Course { string_view id, subject, node, name, stop; int start, weight; };
struct Road {
    string_view id, prev, mode, origin, via, target;
    int from, to;
    string_view sender, title, body, answer, follow, rule, end;
};
struct Chat {
    string_view id, sender, name;
    int from, to, cooldown;
    double weight;
    bool rare;
    string_view body, a, b, next_a, next_b;
};
struct Place { string_view id; double x, z, entry_x, entry_z; };
struct Dialogue { string_view id, title, text; };
#include "race/story_data.inc"

template<typename T, size_t N>
inline const T* find(const T (&items)[N], string_view id) {
    for (auto& row : items) if (row.id == id) return &row;
    return nullptr;
}
inline Vec3 point(string_view id, bool entry = true) {
    const auto* p = find(places, id);
    if (!p) return {};
    return {entry ? p->entry_x : p->x, kRoadY, entry ? p->entry_z : p->z};
}
inline int last(const Dates& dates, string_view key) {
    auto it = dates.find(key);
    return it == dates.end() ? -1000 : it->second;
}

using Random = career::Random;
inline Course course(int day, uint32_t seed) {
    if (day == 0) return courses[0];
    int total = 0;
    for (auto& c : courses) total += c.weight;
    double r = Random::stream(seed, day, 55)() * total;
    for (auto& c : courses) if ((r -= c.weight) < 0) return c;
    return courses[0];
}
// One timetable per save. Draw without replacement so the available mornings
// have distinct subjects. Calendar changes can still move or cancel a lesson.
inline bool free_morning(int day) { return day%7==2 || day%7>=5; }
inline Course weekly_course(int day, uint32_t seed) {
    const int weekday=day%7;
    if (free_morning(day)) return {"","","","","",540,0};
    if (weekday==0) return courses[0];
    bool used[std::size(courses)]{true};
    for (int i : {1,3,4}) {
        int total=0;
        for (size_t j=0;j<std::size(courses);++j) if (!used[j]) total+=courses[j].weight;
        double value=Random::stream(seed,i,55)()*total;
        for (size_t j=0;j<std::size(courses);++j) {
            if (used[j] || (value-=courses[j].weight)>=0) continue;
            if (i==weekday) return courses[j];
            used[j]=true;
            break;
        }
    }
    throw std::logic_error("Missing weekly course");
}
struct Slot { string id; int at, until; };
struct Calendar {
    Course lesson{};
    string meeting, previous, notice;
    bool cancelled = false, rain = false, hidden = false, early = false;
    int road_limit = 0;
    std::vector<Slot> plan;

    void prepare(int day, uint32_t seed, bool alarm, const Dates& history, bool weekly=false) {
        uint32_t k = seed + day * 0x9e3779b9u;
        k = (k ^ (k >> 16)) * 0x85ebca6bu;
        k = (k ^ (k >> 13)) * 0xc2b2ae35u;
        Random r{k ^ (k >> 16)};
        constexpr const char* kinds[]{"meet","online","move","cancel"};
        const bool meeting_day = day % 7 == 0 || r() < .42;
        meeting = !day ? "meet" : meeting_day ? kinds[int(r()*4)] : "none";
        cancelled = day && r() < .18;
        notice = r() < .5 ? "临时点名改成了按座位点。别坐到隔壁班！" : "同桌发来定位，教室在台阶上面，车停楼下。";
        lesson = weekly?weekly_course(day,seed):course(day,seed);
        previous.clear();
        early = alarm;
        if (early) lesson.start -= 3;
        if (day && !cancelled && (lesson.node=="main" || lesson.node=="bo") &&
            Random::stream(seed,day,511)() < .16) {
            previous = lesson.name;
            const Course& other = courses[lesson.node=="main" ? 1 : 0];
            lesson.node = other.node;
            lesson.name = other.name;
            lesson.stop = other.stop;
        }
        rain = day && r() < .32;
        hidden = r() < .075;

        plan.clear();
        auto rng = Random::stream(seed,day,1701);
        double roll = rng();
        bool special = roll >= .95;
        int count = day == 0 ? 3 : roll < .2 ? int(rng()*2) : roll < .75 ? 2+int(rng()*2) :
                    special ? 2 : 4+int(rng()*2);
        road_limit = (count+1)/2;
        int slots = count-road_limit;
        constexpr int hours[]{600,930,1200};
        int first = slots == 1 ? hours[int(rng()*3)] : 600;
        int second = slots == 1 ? 0 : rng()<.5 ? 930 : 1200;
        auto draw = [&](const auto& pool, int at, int duration, bool rare) {
            double sum = 0;
            std::vector<const Chat*> available;
            for (auto& row : pool) {
                int prior = last(history,row.id);
                if (row.rare != rare || row.from > at || at >= row.to ||
                    (prior < day && day-prior < row.cooldown) ||
                    (!plan.empty() && plan.front().id == row.id)) continue;
                available.push_back(&row);
                sum += row.weight;
            }
            if (!sum) return;
            double value = rng()*sum;
            for (auto row : available) if ((value -= row->weight)<0) {
                plan.push_back({string(row->id),at,std::min(at+duration,row->to)});
                break;
            }
        };
        int t1 = slots ? first+int(rng()*45) : 0;
        int t2 = slots>1 ? second+int(rng()*45) : 0;
        if (t1) draw(life,t1,130,special);
        if (t2) draw(life,t2,130,special);
        int quiet = first == 930 || (slots>1 && second==930) ? 1180 : 905;
        draw(talk,quiet+int(rng()*40),80,false);
    }
};

inline double advance(double minute, double seconds, bool attended) {
    auto segment = [&](double end, double rate) {
        if (minute >= end || seconds <= 0) return;
        double dt = std::min(seconds,(end-minute)/rate);
        seconds -= dt;
        minute += dt*rate;
    };
    if (!attended) segment(485,9./210);
    segment(1140,.47);
    segment(1410,.12);
    return minute;
}
inline std::vector<int> study_options(double minute) {
    if (minute < 1110) return {};
    int start = std::max(1150,int(std::ceil(minute)));
    int end = minute < 1275 ? 1275 : 1350;
    std::vector<int> times;
    for (int t : {start+30,start+60,end}) if (t<=1350 && t>=start+5) times.push_back(t);
    std::sort(times.begin(),times.end());
    times.erase(std::unique(times.begin(),times.end()),times.end());
    return times;
}
} // namespace forzero::school
