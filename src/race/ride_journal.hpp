#pragma once
#include "race/exploration.hpp"
#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <string_view>

namespace forzero {

// Honors never feed back into driving, medal eligibility or paint unlocks.
// Map keys include the revision and, for local maps, their package hash.
struct RideJournal {
    RideJournal()=default;
    RideJournal(const RideJournal&)=delete;
    RideJournal& operator=(const RideJournal&)=delete;
    enum Mode { Ride, Race, Practice };
    enum Honor { Finish, Gold, Author, Team, Pursuit, Delivery, Solo1, Solo5, Solo20, Friends1, Friends5, Count };
    struct Rule { const char* id; const char* name; const char* text; int goal; };
    static constexpr Rule rules[Count]{
        {"finish","冲过终点","完成一次个人计时",1},
        {"gold","金色分秒","在有奖牌的计时赛获得金牌或以上",1},
        {"author","超越作者","在计时赛获得一枚作者奖牌",1},
        {"team","领骑者","在可记胜场的车队赛获得第一",1},
        {"pursuit","如影随形","有效完成一次影子追捕",1},
        {"delivery","准时送达","在闪送活动中送达第一单",1},
        {"solo1","稳住节奏","单人保速达成 1 种组合",1},
        {"solo5","巡航能手","单人保速达成 5 种不同组合",5},
        {"solo20","恒速大师","单人保速达成 20 种不同组合",20},
        {"friends1","并肩冲线","在好友房本人保速达成 1 种组合",1},
        {"friends5","同路疾行","在好友房本人保速达成 5 种不同组合",5}
    };
    static constexpr const char* titles[]{"探路者","渐入佳境","熟悉街区","了如指掌"};
    struct Stats {
        double meters=0, seconds=0, peak=0;
        void add(double distance,double dt,double speed);
        double average() const { return seconds>0 ? meters*3.6/seconds : 0; }
    };
    struct Place {
        std::string title, date, next_road;
        int found=0, total=0, stage=0;
        bool local=false;
        Stats riding;
    };
    std::array<Stats,3> session{}, lifetime{};
    std::map<std::string,Place> maps;
    std::map<std::string,std::string> earned;
    bool notices=true;
    std::string current, latest;
    int latest_kind=-1;
    static constexpr const char* filename="ride-journal.json";
    static int stage(int found,int total);
    static int speed_count(const ActivityProgress&,bool shared,int local=-1);
    static Stats sum(const std::array<Stats,3>& totals);
    bool open(const std::filesystem::path& root);
    bool flush();
    // Empty means no selection. No value means this journal is read-only.
    std::optional<std::string_view> next_road() const {
        if (!place_ || blocked_ || path_.empty()) return {};
        return place_->next_road;
    }
    bool remember_road(std::string id);
    bool protected_file() const { return blocked_; }
    bool failed() const { return failed_; }
    bool due() const { return unsaved_seconds_>=30; }
    void change_notices() { notices=!notices; latest.clear(); dirty_=true; }
    void visit(const std::string& identity,const std::string& title,bool local);
    void sync(const ActivityProgress&,const Exploration&,bool team_win,bool history);
    void finish(bool gold,bool author,bool history=false);
    void ride(Mode mode,double travel_change,double seconds,double speed,double free_clock);
private:
    RideJournal& operator=(RideJournal&&)=default;
    std::filesystem::path path_;
    Place* place_=nullptr;
    bool blocked_=false, dirty_=false, failed_=false;
    double unsaved_seconds_=0, latest_free_clock_=-1;
    void grant(Honor id,bool history);
    bool load();
};
} // namespace forzero
