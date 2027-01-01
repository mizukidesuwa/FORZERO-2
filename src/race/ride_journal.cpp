#include "race/ride_journal.hpp"
#include "core/atomic_file.hpp"
#include "core/json.hpp"
#include <cmath>
#include <ctime>

namespace forzero {
namespace {
namespace fs=std::filesystem;
using J=JsonValue;
using Stats=RideJournal::Stats;
std::string day(bool history) {
    if(history) return {};
    const auto now=std::time(nullptr);
    std::tm t{};
#ifdef _WIN32
    if(localtime_s(&t,&now)) return {};
#else
    if(!localtime_r(&now,&t)) return {};
#endif
    char result[16]{};
    return std::strftime(result,sizeof(result),"%Y-%m-%d",&t) ? result : "";
}
void validate(bool ok) { if(!ok) throw std::runtime_error("Invalid ride journal"); }
std::string date_field(const J& v) {
    const auto& date=v.as_string();
    validate(date.empty() || (date.size()==10 && date[4]=='-' && date[7]=='-' &&
        date.find_first_not_of("0123456789-")==std::string::npos));
    return date;
}
J stats(const Stats& s) {
    return J::make_object({{"meters",J::make_number(s.meters)},{"seconds",J::make_number(s.seconds)},
                           {"peak",J::make_number(s.peak)}});
}
Stats read_stats(const J& v) {
    Stats s{v.at("meters").as_number(),v.at("seconds").as_number(),v.at("peak").as_number()};
    validate(s.meters>=0 && s.seconds>=0 && s.peak>=0 && std::isfinite(s.meters+s.seconds+s.peak) &&
             s.seconds<1e12 && s.meters<1e14 && s.peak<1e5 && (!s.meters || s.seconds>0));
    return s;
}
int number(const J& v) {
    const double n=v.as_number();
    validate(n>=0 && n<=2147483647 && n==std::floor(n));
    return int(n);
}
}

int RideJournal::stage(int n,int total) {
    if(n<=0 || n>total) return 0;
    const auto pct=100LL*n/total;
    return pct>=90?4:pct>=50?3:pct>=25?2:1;
}
int RideJournal::speed_count(const ActivityProgress& p,bool shared,int local) {
    const auto it=p.discovered.find(shared?"@explore:1:friends":"@explore:1:solo");
    if(it==p.discovered.end()) return 0;
    return int(std::count_if(it->second.begin(),it->second.end(),[&](std::string_view key){
        const auto slash=key.find('/'),at=key.find('@'),hash=key.find('#');
        if(slash==key.npos || !at || at>=slash || at+1>=slash) return false;
        if(hash<slash && (hash<=at+1 || hash+1>=slash)) return false;
        if(local>=0 && (hash<slash)!=bool(local)) return false;
        const auto last=key.rfind('/');
        if(key.substr(last)!="/bike" && key.substr(last)!="/trail") return false;
        const auto lap=key.rfind('/',last-1);
        if(lap==key.npos || lap<slash+4 || lap+1>=last || key[lap-2]!='/' ||
           (key[lap-1]!='r' && key[lap-1]!='f')) return false;
        const auto count=key.substr(lap+1,last-lap-1);
        return count.front()!='0' && count.find_first_not_of("0123456789")==key.npos;
    }));
}
RideJournal::Stats RideJournal::sum(const std::array<Stats,3>& totals) {
    Stats result;
    for(const auto& s:totals) result.add(s.meters,s.seconds,s.peak);
    return result;
}
void RideJournal::Stats::add(double distance,double dt,double speed) {
    meters+=distance;
    seconds+=dt;
    peak=std::max(peak,speed);
}
void RideJournal::visit(const std::string& identity,const std::string& title,bool local) {
    current=identity;
    place_=&maps[current];
    if(place_->title!=title || place_->local!=local) {
        place_->title=title;
        place_->local=local;
        dirty_=true;
    }
    latest_free_clock_=-1;
}
void RideJournal::ride(Mode mode,double travel_change,double seconds,double speed,double free_clock) {
    if(!place_ || !(seconds>0)) return;
    // Free riding uses the restored simulation clock. Automatic lead-in never
    // reaches this function. Only live input past the pre-rewind high counts.
    if(mode==Ride) {
        if(free_clock<=latest_free_clock_+seconds*.25) return;
        latest_free_clock_=free_clock;
    }
    const double distance=std::abs(travel_change);
    speed=std::abs(speed);
    if(!std::isfinite(speed+distance+seconds) || distance<.05*seconds || distance>(speed+6)*seconds) return;
    session[mode].add(distance,seconds,speed);
    lifetime[mode].add(distance,seconds,speed);
    place_->riding.add(distance,seconds,speed);
    dirty_=true;
    unsaved_seconds_+=seconds;
}
void RideJournal::grant(Honor id,bool history) {
    if(earned.contains(rules[id].id)) return;
    earned.emplace(rules[id].id,day(history));
    dirty_=true;
    if(!history && notices) { latest=rules[id].name; latest_kind=id; }
}
void RideJournal::finish(bool gold,bool author,bool history) {
    grant(Finish,history);
    if(gold || author) grant(Gold,history);
    if(author) grant(Author,history);
}
void RideJournal::sync(const ActivityProgress& p,const Exploration& e,bool team_win,bool history) {
    if(team_win) grant(Team,history);
    if(p.wins>0) grant(Pursuit,history);
    if(p.total_deliveries>0) grant(Delivery,history);
    for(bool shared:{false,true}) {
        const int count=speed_count(p,shared);
        for(int i=shared?Friends1:Solo1;i<(shared?Count:Friends1);++i)
            if(count>=rules[i].goal) grant(Honor(i),history);
    }
    if(!place_ || e.sections().empty() || e.status()!=segments::Status::Ready) return;
    const int n=e.found(p), total=int(e.sections().size());
    if(place_->found!=n || place_->total!=total) {
        dirty_=true;
        place_->total=total;
        place_->found=n;
    }
    const int rank=stage(n,total);
    if(rank<=place_->stage) return;
    place_->stage=rank;
    place_->date=day(history);
    dirty_=true;
    if(!history && notices) { latest=titles[rank-1]; latest_kind=Count; }
}
bool RideJournal::open(const fs::path& root) {
    *this=RideJournal{};
    path_=root/filename;
    std::error_code ec;
    const bool exists=fs::exists(path_,ec);
    if(ec || (exists && !load())) {
        *this=RideJournal{};
        blocked_=true;
    }
    return !blocked_;
}
bool RideJournal::load() {
    try {
        if(fs::file_size(path_)>16*1024*1024) return false;
        const auto root=parse_json_file(path_.string());
        if(root.at("schema").as_string()!="forzero-ride-journal-v1") return false;
        notices=root.at("notices").as_bool();
        const auto& totals=root.at("riding").as_array();
        validate(totals.size()==lifetime.size());
        for(int i=0;i<3;++i) lifetime[i]=read_stats(totals[i]);
        for(const auto& [key,v]:root.at("honors").as_object()) {
            validate(std::any_of(std::begin(rules),std::end(rules),[&](const auto& r){return key==r.id;}));
            validate(earned.emplace(key,date_field(v)).second);
        }
        for(const auto& [key,v]:root.at("maps").as_object()) {
            validate(!key.empty() && key.size()<2048 && !maps.contains(key));
            auto& m=maps[key];
            m.title=v.at("title").as_string();
            m.date=date_field(v.at("date"));
            m.local=v.at("local").as_bool();
            m.stage=number(v.at("stage")); m.found=number(v.at("found")); m.total=number(v.at("total"));
            validate(m.stage<=4 && m.found<=m.total && m.title.size()<2048);
            m.riding=read_stats(v.at("riding"));
            if (const auto* entry=v.find("nextRoad")) {
                m.next_road=entry->as_string();
                validate(!m.next_road.empty() && m.next_road.size()<2048);
            }
        }
        return true;
    } catch(const std::exception&) { return false; }
}
bool RideJournal::remember_road(std::string id) {
    if (!next_road() || id.size()>=2048) return false;
    if (id==place_->next_road) return true;
    id.swap(place_->next_road);
    dirty_=true;
    if (flush()) return true;
    id.swap(place_->next_road);
    return false;
}
bool RideJournal::flush() {
    if(blocked_) return false;
    if(path_.empty() || !dirty_) return true;
    unsaved_seconds_=0;
    failed_=true;
    try {
        J honors=J::make_object(),places=J::make_object();
        J::Array riding;
        for(const auto& s:lifetime) riding.push_back(stats(s));
        for(const auto& [id,date]:earned) honors.set(id,J::make_string(date));
        for(const auto& [id,m]:maps) {
            auto place=J::make_object({{"title",J::make_string(m.title)},{"local",J::make_bool(m.local)},
                {"date",J::make_string(m.date)},{"stage",J::make_number(m.stage)},{"found",J::make_number(m.found)},
                {"total",J::make_number(m.total)},{"riding",stats(m.riding)}});
            if (!m.next_road.empty()) place.set("nextRoad",J::make_string(m.next_road));
            places.set(id,std::move(place));
        }
        auto data=to_json_string(J::make_object({{"schema",J::make_string("forzero-ride-journal-v1")},
            {"notices",J::make_bool(notices)},{"honors",std::move(honors)},{"maps",std::move(places)},
            {"riding",J::make_array(std::move(riding))}}));
        if(data.size()+1>16*1024*1024) return false;
        fs::create_directories(path_.parent_path());
        AtomicFile file(path_);
        file.stream()<<data<<'\n';
        if(!file.commit()) return false;
        dirty_=failed_=false;
        return true;
    } catch(const std::exception&) { return false; }
}
} // namespace forzero
