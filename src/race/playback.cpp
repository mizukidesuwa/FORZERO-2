#include "race/playback.hpp"
#include "core/atomic_file.hpp"
#include "world/map_library.hpp"
#include "world/official_maps.hpp"
#include "world/work_barrier.hpp"
#include "race/tuning_io.hpp"
#include "race/route_store.hpp"
#include "online/friends.hpp"

#include <cmath>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace forzero {
namespace {
namespace fs = std::filesystem;
using Frame = PlaybackFrame;
bool manual_file(std::string_view id) {
    return id.starts_with("ride-") && id.size()>5 && id.size()<=25 &&
           id.find_first_not_of("0123456789",5)==std::string_view::npos;
}
std::string ride_date(const std::string& id) {
    if (id.size()!=21) return id.substr(5);
    const auto seconds=std::time_t(std::stoll(id.substr(5))/1000000);
    std::tm t{};
#ifdef _WIN32
    if (localtime_s(&t,&seconds)) return id.substr(5);
#else
    if (!localtime_r(&seconds,&t)) return id.substr(5);
#endif
    char label[32]{};
    std::strftime(label,sizeof(label),"%Y-%m-%d %H:%M:%S",&t);
    return label;
}
constexpr size_t max_frames=RunRecord::max_samples;
constexpr size_t header_limit=524288, traffic_limit=350000, file_limit=16*1024*1024;
constexpr const char* chase_slots[]{"chase:1","chase:2","chase:3","district:1","district:2"};
constexpr const char* chase_files[]{"chase1","chase2","chase3","district1","district2"};
constexpr int chase_rounds=FriendsRoom::kChaseRounds;
constexpr int district_rounds=FriendsRoom::kDistrictRounds;
static_assert(std::size(chase_files)==chase_rounds+district_rounds && std::size(chase_files)==std::size(chase_slots));

#include "playback_traffic.inl"

double turn(double a,double b,double t) {
    return a+std::atan2(std::sin(b-a),std::cos(b-a))*t;
}

Frame capture(double ms,const Rider& r,double scene,double traffic,double brake,std::optional<SkySample> sky) {
    return {ms,scene,traffic,r.position,r.heading,r.speed,r.steering,r.travel,r.lean,
            r.has_terrain_contact?r.terrain_contact.pitch:0.,r.stand,r.tuck,r.pedal_phase,
            r.suspension.front.travel,r.suspension.rear.travel,brake,r.yaw_rate,r.slide_angle,false,r.foot_step,sky,
            r.crash_time,r.fall_roll,r.contact_impulse,r.air_pitch,r.air_yaw,r.front_lift-r.rear_lift};
}

void apply_motion(Frame& f,const GhostMotion& m) {
    f.lean=m.lean; f.pitch=m.pitch; f.stand=m.stand; f.tuck=m.tuck;
    f.pedal=m.pedal; f.front=m.front; f.rear=m.rear; f.foot=m.foot;
}

GhostPose as_ghost(const Frame& g,VehicleId vehicle) {
    return {g.position,g.heading,g.speed,g.travel,g.steering,vehicle,
            {g.lean,g.pitch,g.stand,g.tuck,g.pedal,g.front,g.rear,g.foot}};
}

void pose(Rider& r,VehicleId vehicle,const Frame& f) {
    r.vehicle=vehicle;
    r.position=f.position;
    r.heading=f.heading;
    r.speed=f.speed;
    r.steering=f.steering;
    r.travel=f.travel;
    r.lean=f.lean;
    r.has_terrain_contact=true;
    r.terrain_contact.pitch=f.pitch;
    r.stand=f.stand;
    r.tuck=f.tuck;
    r.pedal_phase=f.pedal;
    r.foot_step=f.foot;
    r.has_suspension=true;
    r.suspension.front.travel=f.front;
    r.suspension.rear.travel=f.rear;
    r.yaw_rate=f.yaw;
    r.slide_angle=f.slide;
    r.crash_time=f.crash;
    r.fall_roll=f.roll;
    r.contact_impulse=f.impact;
    r.air_pitch=f.air_pitch;
    r.air_yaw=f.air_yaw;
    r.front_lift=std::max(0.,f.lift);
    r.rear_lift=std::max(0.,-f.lift);
}

bool jump(const Frame& a,const Frame& b) {
    const double dt=b.ms-a.ms;
    const double d=std::hypot(a.position.x-b.position.x,a.position.z-b.position.z);
    return d>std::max(18.,dt*.05) || (d>1 && dt>=1999.99 && a.travel==b.travel);
}

std::string elapsed(double ms) {
    auto n=static_cast<long long>(std::round(ms));
    std::ostringstream out;
    out<<n/60000<<':'<<std::setfill('0')<<std::setw(2)<<(n/1000)%60<<'.'<<std::setw(3)<<n%1000;
    return out.str();
}

// Like ghost-replay.js, restore old relative heights only on the original map.
PlaybackTrack reference(const RunRecord& pb, MapWorldQuery& world) {
    PlaybackTrack result;
    result.splits=pb.splits_ms;
    for (const auto& s:pb.samples) {
        Frame f{};
        f.ms=s.t_ms;
        f.position={s.x,world.ride_elevation(s.x,s.z)+s.y_rel,s.z};
        f.heading=s.heading;
        f.speed=s.speed;
        f.travel=s.travel;
        f.steering=s.steering;
        apply_motion(f,s.motion);
        f.disconnected=!result.frames.empty() && jump(result.frames.back(),f);
        result.frames.push_back(f);
    }
    return result;
}
} // namespace

bool PlaybackTrack::covers(double ms) const {
    if (frames.empty() || ms<frames.front().ms || ms>duration()) return false;
    auto it=std::lower_bound(frames.begin(),frames.end(),ms,[](const Frame& f,double t){return f.ms<t;});
    return it->ms==ms || !it->disconnected;
}

PlaybackFrame PlaybackTrack::at(double ms) const {
    if (frames.empty()) return {};
    auto it=std::lower_bound(frames.begin(),frames.end(),ms,[](const Frame& f,double t){return f.ms<t;});
    if (it==frames.end()) return frames.back();
    if (it==frames.begin() || it->ms==ms) return *it;
    const auto &a=*(it-1), &b=*it;
    if (b.disconnected) return a;
    const double t=(ms-a.ms)/(b.ms-a.ms);
    auto lerp=[&](double x,double y){return mix(x,y,t);};
    auto sky=a.sky;
    if (sky && b.sky) {
        // Cross midnight along the short arc. Replaying a cut never fast-forwards through a day.
        const auto& to=*b.sky;
        const double delta=std::remainder(to.minute-sky->minute,1440.);
        sky->minute=std::fmod(1440.+sky->minute+delta*t,1440.);
        sky->cloud=float(lerp(sky->cloud,to.cloud));
        sky->mist=float(lerp(sky->mist,to.mist));
        sky->rain=float(lerp(sky->rain,to.rain));
        sky->wet=float(lerp(sky->wet,to.wet));
        sky->wind={lerp(sky->wind.x,to.wind.x),lerp(sky->wind.z,to.wind.z)};
    }
    return {ms,lerp(a.scene,b.scene),lerp(a.traffic,b.traffic),
            {lerp(a.position.x,b.position.x),lerp(a.position.y,b.position.y),lerp(a.position.z,b.position.z)},
            turn(a.heading,b.heading,t),lerp(a.speed,b.speed),lerp(a.steering,b.steering),lerp(a.travel,b.travel),
            lerp(a.lean,b.lean),lerp(a.pitch,b.pitch),lerp(a.stand,b.stand),lerp(a.tuck,b.tuck),
            turn(a.pedal,b.pedal,t),lerp(a.front,b.front),lerp(a.rear,b.rear),lerp(a.brake_pitch,b.brake_pitch),
            lerp(a.yaw,b.yaw),lerp(a.slide,b.slide),false,lerp(a.foot,b.foot),sky,
            a.crash>0?lerp(a.crash,b.crash):0.,lerp(a.roll,b.roll),a.impact,
            lerp(a.air_pitch,b.air_pitch),turn(a.air_yaw,b.air_yaw,t),lerp(a.lift,b.lift),a.target};
}

void Playback::bind(const std::string& root,const MapWorldQuery& world) {
    if (manual_) end_manual();
    *this=Playback{};
    root_=root;
    campus_=world.campus();
    revision_=world.map_revision();
    if (!root.empty()) {
        load(timed_,"timed");
        load(delivery_,"delivery");
        load(courier_,"courier");
        load(pursuit_,"pursuit");
        const auto prefix=map_stem(campus_,revision_)+"_";
        std::error_code ec;
        for (fs::directory_iterator it(fs::path(root)/"playback",ec),end;!ec && it!=end;it.increment(ec)) {
            const auto path=it->path();
            const auto stem=path.stem().generic_u8string();
            const std::string name(stem.begin(),stem.end());
            if (path.extension()==".jsonl" && name.starts_with(prefix) && manual_file(name.substr(prefix.size()))
                && !it->is_symlink(ec) && it->is_regular_file(ec)) rides_.push_back(name.substr(prefix.size()));
        }
        std::sort(rides_.rbegin(),rides_.rend());
        for(size_t i=0;i<chases_.size();++i) load(chases_[i],chase_files[i]);
    }
}

bool Playback::begin_manual() {
    if (active() || manual_ || root_.empty()) return false;
    manual_=true;
    manual_cut_=false;
    recording_=Kind::None;
    result_.clear();
    return true;
}

bool Playback::end_manual() {
    if (!manual_) return false;
    manual_=false;
    manual_cut_=false;
    if (recording_!=Kind::Manual) return false;
    recording_=Kind::None;
    auto& frames=attempt_.main.frames;
    if (tail_.ms>frames.back().ms) {
        const bool cut=frames.size()>=max_frames && frames.back().disconnected;
        if (frames.size()>=max_frames) frames.pop_back();
        tail_.disconnected=cut || jump(frames.back(),tail_);
        frames.push_back(tail_);
    }
    if (frames.size()<2) return false;
    attempt_.main.splits={frames.back().ms};
    manual_ride_=std::move(attempt_);
    auto stamp=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    do {
        manual_file_="ride-"+std::to_string(stamp++);
    } while (std::find(rides_.begin(),rides_.end(),manual_file_)!=rides_.end());
    rides_.insert(rides_.begin(),manual_file_);
    return save(manual_ride_,manual_file_.c_str());
}

bool Playback::open_result() {
    return !result_.empty() && open(result_);
}

void Playback::record(double dt,const Rider& r,double scene,double traffic_sec,
                      const TimeTrialSession& trial,const ActivitySession& event,MapWorldQuery& world,
                      const std::string& paint,WeatherKind weather,double brake,const TrafficSystem* traffic,
                      SkinPtr skin,const RivalPose* peer,BikeStyle look,const BikeParts& parts,std::span<const RivalPose> peers,
                      bool chasing,const DrivingTuning& tuning,std::optional<SkySample> sky) {
    if (active() || !(dt>0) || !std::isfinite(dt)) return;
    if (campus_!=world.campus() || revision_!=world.map_revision()) bind(trial.save_root(),world);
    auto init=[&](PlaybackRecord& out) {
        out={};
        out.vehicle=r.vehicle;
        out.paint=paint;
        out.revision=revision_;
        out.weather=weather;
        out.sky=sky;
        out.skin=skin;
        out.parts=parts;
        out.tuning=tuning;
        out.look=look;
        if (traffic && (traffic->dynamic() || traffic->actors().empty()))
            out.traffic=std::make_shared<TrafficSystem>(*traffic);
    };
    const bool activity=!chasing && event.active() && !event.countdown();
    const bool free=!chasing && !event.active() && trial.phase()==TrialPhase::FreeRide;
    if (manual_ && (!free || (recording_==Kind::Manual && (attempt_.vehicle!=r.vehicle ||
        attempt_.look!=look || attempt_.skin!=skin || attempt_.parts!=parts || attempt_.paint!=paint)))) end_manual();
    const bool finished=activity ? !event.running() : trial.phase()==TrialPhase::Finished;
    const Kind kind=activity ? (event.chase()?Kind::Pursuit:event.fixed_target()?Kind::Delivery:Kind::Courier) :
        manual_ ? Kind::Manual : (trial.phase()==TrialPhase::Racing || finished) ?
        (chasing?Kind::Chase:Kind::Timed) : Kind::None;
    if (kind==Kind::None) {
        if (recording_!=Kind::None) attempt_={};
        recording_=Kind::None;
        terminal_=false;
        result_.clear();
        return;
    }
    auto sample=[&](double time) {
        auto frame=capture(time,r,scene,traffic_sec,brake,sky);
        if (const auto* site=event.target()) frame.target=Vec3{site->x,site->y,site->z};
        return frame;
    };
    const double ms=activity ? event.elapsed_ms() : manual_ ?
        (recording_==Kind::Manual ? last_ms_:0.)+dt*1000 : trial.elapsed_ms();
    if (finished && terminal_ && kind==recording_ && ms==last_ms_) return;
    if (finished && (recording_!=kind || ms<last_ms_)) {
        // The recorder never saw the start. Do not manufacture a full run
        // from a lone finish pose, or expose the last successful result.
        result_.clear();
        return;
    }
    // A retry can restart at exactly the same time before a countdown sample
    // reaches this recorder. Its traffic history belongs to the new attempt.
    const bool restarted=kind==Kind::Timed && traffic && attempt_.traffic &&
                         traffic->generation()!=attempt_.traffic->generation();
    if (kind!=recording_ || ms<last_ms_ || terminal_ || restarted) {
        init(attempt_);
        result_.clear();
        recording_=kind;
        missing_={};
        last_peer_={};
        interval_=112;
        if (chasing) {
            attempt_.title=trial.active_route().name;
        } else if (manual_) {
            attempt_.title="自由骑行";
            attempt_.finish="录制结束";
        } else if (activity) {
            attempt_.title=event.chase() ? "单人追捕" : !event.fixed_target() ? "连续闪送" :
                event.target() ? std::string(event.target()->name) : "定点闪送";
        } else {
            attempt_.title=trial.active_route().name;
            attempt_.finish="已完赛";
            if (const auto& old=trial.pb_record(); !trial.team() && !peer && peers.empty() && old && old->vehicle==r.vehicle && !trial.last_was_new_pb()) {
                if (const auto* ghost=trial.best_ghost(world)) attempt_.reference=reference(*ghost,world);
                else
                    warning_="旧成绩 "+elapsed(old->time_ms)+"，缺少匹配的地图或轨迹，未叠加影子。";
            }
        }
        attempt_.main.frames.push_back(sample(0));
        record_street(attempt_,attempt_.main.frames.back(),traffic,world);
    }
    last_ms_=ms;
    terminal_=finished;
    // Online seats are stable across packet loss and reordering. Offline
    // rivals use their names instead. Do not bridge a missing interval.
    if(peers.empty() && peer) peers={peer,1};
    RivalPose runner;
    if (kind==Kind::Pursuit && event.replay_runner()) {
        static_cast<GhostPose&>(runner)=*event.replay_runner();
        runner.name="逃跑者";
        runner.paint="classic";
        peers={&runner,1};
    }
    if(attempt_.reference.frames.empty()) {
        auto& people=attempt_.peers;
        std::array<const RivalPose*,3> visible{};
        for(const auto& p:peers) {
            const std::string_view name=p.name.empty()?std::string_view("对手"):std::string_view(p.name);
            auto it=std::find_if(people.begin(),people.end(),[&](const PlaybackPeer& person) {
                return person.seat==p.seat && (p.seat>=0 || person.name==name);
            });
            size_t i=size_t(it-people.begin());
            if(i>=visible.size())continue;
            if(it==people.end()) {
                people.push_back({p.seat,std::string(name),p.paint,p.skin,p.vehicle,{}});
                if(i==0) attempt_.peer=name;
            }
            if(p.skin)people[i].skin=p.skin;
            visible[i]=&p;
        }
        for(size_t i=0;i<people.size();++i) {
            auto& ref=people[i].track.frames;
            auto& last=last_peer_[i];
            if(!visible[i]){
                if(last && !ref.empty() && ref.size()<max_frames && ref.back().ms<last->ms)
                    ref.push_back(*last);
                missing_[i]=true;
                continue;
            }
            const auto& p=*visible[i];
            Frame f{};
            f.ms=ms;
            f.position=p.position;
            f.heading=p.heading;
            f.speed=p.speed;
            f.steering=p.steering;
            f.travel=p.travel;
            apply_motion(f,p.motion);
            last=f;
            if(!ref.empty() && (ms<=ref.back().ms || (!missing_[i] && !finished && ms-ref.back().ms<interval_)))continue;
            f.disconnected=!ref.empty() && (missing_[i] || jump(ref.back(),f));
            missing_[i]=false;
            if(ref.size()>=max_frames) {
                size_t n=0;
                for(size_t j=0;j<ref.size();j+=2) {
                    if(j && ref[j-1].disconnected)ref[j].disconnected=true;
                    ref[n++]=ref[j];
                }
                ref.resize(n);
            }
            ref.push_back(f);
        }
    }
    auto& frames=attempt_.main.frames;
    if (chasing || manual_) tail_=sample(ms);
    const bool stop=kind==Kind::Courier && event.deliveries()>int(attempt_.main.splits.size());
    if (stop && !finished && attempt_.main.splits.size()<8192) attempt_.main.splits.push_back(ms);
    const bool impact=(frames.back().crash>0)!=(r.crash_time>0) || r.contact_impulse>frames.back().impact+.25;
    // A reset can return to the same road only centimetres away. Record
    // the first real post-reset sample even between regular sample times.
    if (ms>frames.back().ms && (finished || stop || impact || manual_cut_ || ms-frames.back().ms>=interval_)) {
        if (frames.size()>=max_frames) {
            size_t keep=1;
            for (size_t i=2;i<frames.size();i+=2) {
                auto& f=frames[i];
                f.disconnected=f.disconnected || frames[i-1].disconnected;
                frames[keep++]=f;
            }
            frames[keep++]=frames.back();
            frames.resize(keep);
            interval_*=2;
        }
        auto f=sample(ms);
        f.disconnected=manual_cut_ || jump(frames.back(),f);
        manual_cut_=false;
        record_street(attempt_,f,traffic,world);
        frames.push_back(f);
    }
    if (!finished || frames.size()<2) return;
    if (activity) {
        attempt_.main.splits.push_back(ms);
        attempt_.finish=event.phase()==ActivityPhase::Caught?"已抓获":event.phase()==ActivityPhase::Escaped?"已逃脱":
                        event.phase()==ActivityPhase::Timeout?"已超时":"已送达";
        result_=kind==Kind::Pursuit?"pursuit":kind==Kind::Courier?"courier":"delivery";
        auto& dest=kind==Kind::Pursuit?pursuit_:kind==Kind::Courier?courier_:delivery_;
        dest=std::move(attempt_);
        save(dest,result_.c_str());
    } else if (kind==Kind::Timed && trial.last_record()) {
        result_="timed";
        attempt_.main.splits=trial.last_record()->splits_ms;
        timed_=std::move(attempt_);
        // Long races can exceed the rolling reaction log. Keep the rider
        // track but never substitute a fresh formation for lost history.
        if (timed_.traffic && timed_.traffic->dynamic() && timed_.traffic->race_record().empty())
            timed_.traffic.reset();
        save(timed_,"timed");
    }
}

// Only a settled round has an authoritative duration. Match both endpoints
// to the room clock, using the same time scale for every visible participant.
void Playback::finish_chase(int round,int hunter,int me,const std::array<int,4>& results,const std::string& caption) {
    if(recording_!=Kind::Chase) return;
    recording_=Kind::None;
    auto rec=std::move(attempt_);
    const bool district=!caption.empty();
    if(round<1 || round>(district?district_rounds:chase_rounds) || hunter<0 || hunter>=int(results.size()) ||
       me<0 || me>=int(results.size()) || results[hunter]<0 || results[me]<0 || last_ms_<=0) return;
    const int end=results[hunter]>0?results[hunter]:FriendsRoom::kChaseDurationMs;
    if(end>(district?FriendsRoom::kDistrictDurationMs:FriendsRoom::kChaseDurationMs) ||
       *std::max_element(results.begin(),results.end())!=end) return;
    auto align=[&](PlaybackTrack& track,const Frame* tail) {
        if(tail && !track.frames.empty() && tail->ms>track.duration()) {
            auto f=*tail;
            f.disconnected=jump(track.frames.back(),f);
            track.frames.push_back(f);
        }
        for(auto& f:track.frames) f.ms=f.ms==last_ms_?end:f.ms/last_ms_*end;
    };
    align(rec.main,&tail_);
    for (auto& f:rec.street) f.ms=f.ms/last_ms_*end;
    for(size_t i=0;i<rec.peers.size();++i) {
        auto& p=rec.peers[i];
        align(p.track,!missing_[i] && last_peer_[i]?&*last_peer_[i]:nullptr);
        p.name+=(p.seat==hunter?"  捉人":"  逃跑");
    }
    for(int t:results) if(t>0 && t<end) rec.main.splits.push_back(t);
    auto& times=rec.main.splits;
    std::sort(times.begin(),times.end());
    times.erase(std::unique(times.begin(),times.end()),times.end());
    times.push_back(end);
    const std::string result=district?caption:me==hunter?(results[hunter]?"全部抓获":"未抓全"):
        results[me]==FriendsRoom::kChaseDurationMs?"逃脱":elapsed(results[me])+" 被抓";
    rec.title="第 "+std::to_string(round)+" 轮  "+result+"  "+rec.title;
    rec.finish="本轮结束";
    const auto slot=round-1+(district?chase_rounds:0);
    chases_[slot]=std::move(rec);
    result_=chase_slots[slot];
    save(chases_[slot],chase_files[slot]);
}

JourneyPage Playback::menu(bool allow_manual) const {
    JourneyPage page{"骑行回放","当前地图的最近记录",warning_};
    auto add=[&](const PlaybackRecord& rec,const char* name,const std::string& id,const char* file=nullptr) {
        if (rec.main.frames.empty()) return;
        const bool match=rec.revision==revision_;
        std::string details=elapsed(rec.main.duration());
        if (!match) {
            details+="  地图版本不同";
            for (double t:rec.main.splits) details+="  "+elapsed(t);
            page.rows.push_back({std::string(name)+"  "+rec.title+"\n"+details,{},id,false});
        } else {
            details+=rec.vehicle==VehicleId::Trail?"  摩托车":"  自行车";
            if (!rec.peers.empty()) details+="  "+std::to_string(rec.peers.size())+" 名对手";
            else if (!rec.reference.frames.empty())
                details+=rec.traffic && rec.traffic->dynamic() ? "  原最佳仅供走线参考" : "  可与原最佳对比";
            page.rows.push_back({std::string(name)+"  "+rec.title,details,id});
            const std::string key=file?file:id;
            if(!root_.empty() && !unsaved_.contains(key) && !id.starts_with("friend:"))
                page.rows.push_back({"导出"+std::string(name)+"回放",rec.title,"share:"+key});
        }
    };
    add(timed_,"计时","timed");
    add(delivery_,"定点闪送","delivery");
    add(courier_,"闪送","courier");
    add(pursuit_,"追捕","pursuit");
    for(size_t i=0;i<chases_.size();++i) add(chases_[i],i<chase_rounds?"捉人":"街区捉人",chase_slots[i],chase_files[i]);
    if (page.rows.empty() && rides_.empty() && imported_.empty() && page.body.empty()) page.body="结束比赛或录制自由骑行后，可在这里查看全程。";
    if (allow_manual && !root_.empty())
        page.rows.insert(page.rows.begin(),manual_ ? JourneyRow{"结束并保存录制","保存为独立回放文件","record"} :
                                                      JourneyRow{"录制自由骑行","独立保存，回放暂停后可设门","record"});
    for (const auto& id:rides_) {
        const auto stamp=ride_date(id);
        page.rows.push_back({"自由骑行  "+stamp,"观看完整录制",id});
        if (!unsaved_.contains(id) && !protected_.contains(id)) page.rows.push_back({"导出自由骑行回放",stamp,"share:"+id});
    }
    for (size_t i=0;i<imported_.size();++i) add(imported_[i],"友人","friend:"+std::to_string(i));
    page.rows.push_back({"打开友人回放","二代 JSONL，换图后需重新载入","import"});
    page.rows.push_back({"导入一代回放","一代影子或含友人记录的备份 JSON","import-legacy"});
    return page;
}

bool Playback::open(const std::string& id) {
    if (active()) return false;
    const PlaybackRecord* rec=id=="timed"?&timed_:id=="delivery"?&delivery_:id=="courier"?&courier_:
                              id=="pursuit"?&pursuit_:nullptr;
    if (manual_file(id) && std::find(rides_.begin(),rides_.end(),id)!=rides_.end()) {
        if (id!=manual_file_) {
            manual_ride_={};
            load(manual_ride_,id.c_str());
            manual_file_=id;
        }
        rec=&manual_ride_;
    }
    for(size_t i=0;i<chases_.size();++i) if(id==chase_slots[i]) rec=&chases_[i];
    for(size_t i=0;i<imported_.size();++i)
        if(id=="friend:"+std::to_string(i)) { rec=&imported_[i]; break; }
    if (!rec || rec->main.frames.empty() || rec->revision!=revision_) return false;
    current_=rec;
    manual_cuts_.clear();
    if (rec==&manual_ride_) {
        for (const auto& f:rec->main.frames) if (f.disconnected) manual_cuts_.push_back(f.ms);
    }
    ms_=0;
    rate_=0;
    playing_=true;
    focus_=0;
    map_=false;
    roadside_=false;
    refresh(true);
    return true;
}

bool Playback::can_mark_route() const {
    return current_==&manual_ride_ && !manual_ && !root_.empty() && !manual_file_.empty() &&
           current_->main.frames.size()>1 && !versioned_.contains(manual_file_) &&
           !unsaved_.contains(manual_file_) && !protected_.contains(manual_file_);
}

void Playback::edit_route(PlaybackRouteAction action,MapWorldQuery& world) {
    using A=PlaybackRouteAction;
    if (!can_mark_route() || campus_!=world.campus() || revision_!=world.map_revision()) return;
    auto& marks=draft_.marks;
    auto& note=draft_.note;
    const auto& frames=current_->main.frames;
    playing_=false;
    note.clear();
    if (action==A::Cancel) { draft_={}; return; }
    if (action==A::Continue) { draft_.preview=false; return; }
    if (action==A::Undo) {
        draft_.preview=false;
        if (!marks.empty()) marks.pop_back();
        return;
    }
    if (action==A::Preview) {
        if (marks.size()>=2) {
            draft_.preview=true;
            map_=true;
        } else note="再选一处作终点";
        return;
    }
    if (action==A::Save) {
        if (!draft_.preview || !map_ || marks.size()<2) return;
        // Use the existing workshop writer so a playback cannot provide
        // route IDs or overwrite an existing course or its personal best.
        TimeTrialSession workshop;
        workshop.set_save_root(root_);
        for (auto i:marks) {
            const auto& f=frames[i];
            if (!workshop.drop_gate(f.position,f.heading,world)) {
                note="检查门间距不足，请调整";
                return;
            }
        }
        if (const auto route=workshop.save_workshop(world)) {
            draft_={};
            draft_.note="已另存为「"+route->name+"」";
        } else note="保存失败，已保留选点";
        return;
    }
    if (action!=A::Mark || draft_.preview || frames.empty()) return;
    // Snap to an actual sample, never an interpolated point across a cut.
    auto it=std::lower_bound(frames.begin(),frames.end(),ms_,[](const auto& f,double t){return f.ms<t;});
    if (it==frames.end() || (it!=frames.begin() && ms_-(it-1)->ms < it->ms-ms_)) --it;
    const auto index=std::size_t(it-frames.begin());
    const auto& p=it->position;
    if (!marks.empty()) {
        if (index<=marks.back()) { note="请在上一道门之后选点";return; }
        const auto prev=frames.begin()+marks.back();
        if (std::hypot(p.x-prev->position.x,p.z-prev->position.z)<10.) {
            note="请离上一道门至少 10 米";return;
        }
        const auto cut=std::upper_bound(manual_cuts_.begin(),manual_cuts_.end(),prev->ms);
        if (cut!=manual_cuts_.end() && *cut<=it->ms) {
            note="中间有轨迹断点，请分开设门";return;
        }
    }
    if (world.flyover_at(p.x,p.z)) { note="桥层重叠，请在别处设门";return; }
    if (it->crash>0 || it->speed<-.05 || !world.in_bounds(p.x,p.z) ||
        std::abs(p.y-world.ride_elevation(p.x,p.z)-kRoadY)>.55 ||
        !world.safe_to_ride(p.x,p.z,true,false)) {
        note="请在平稳前行的路面设门";return;
    }
    marks.push_back(index);
    ms_=it->ms;
    refresh(true);
}

double Playback::rate() const { return rate_?2.:1.; }

void Playback::update(double dt) {
    if (!active() || !playing_ || !(dt>0) || !std::isfinite(dt)) return;
    ms_=std::min(duration_ms(),ms_+1000*dt*rate());
    if (ms_>=duration_ms()) playing_=false;
    refresh();
}

void Playback::seek(double fraction) {
    if (!active() || !std::isfinite(fraction)) return;
    draft_.note.clear();
    draft_.preview=false;
    ms_=clamp(fraction,0.,1.)*duration_ms();
    playing_=false;
    refresh(true);
}

void Playback::command(PlaybackCommand action) {
    if (!active()) return;
    using C=PlaybackCommand;
    const auto& splits=current_->main.splits;
    if (action==C::Toggle || action==C::Previous || action==C::Next) draft_.preview=false;
    const auto before=ms_;
    switch(action) {
    case C::Exit: stop(); return;
    case C::Toggle:
        if (ms_>=duration_ms()) ms_=0;
        playing_=!playing_;
        break;
    case C::Previous: {
        const auto it=std::lower_bound(splits.begin(),splits.end(),ms_-.001);
        ms_=it==splits.begin() ? 0 : *(it-1);
        playing_=false;
        break;
    }
    case C::Next: {
        const auto it=std::upper_bound(splits.begin(),splits.end(),ms_+.001);
        ms_=it==splits.end() ? duration_ms() : *it;
        playing_=false;
        break;
    }
    case C::Rate: rate_=1-rate_; break;
    case C::Switch: if (comparing()) focus_=(focus_+1)%(1+std::max(size_t(1),current_->peers.size())); break;
    case C::Map: map_=!map_; draft_.preview=false; break;
    case C::Camera: roadside_=!roadside_; map_=false; draft_.preview=false; break;
    }
    refresh(ms_!=before);
}

const PlaybackTrack& Playback::comparison() const {
    return current_->peers.empty()?current_->reference:current_->peers.at(focus_?focus_-1:0).track;
}

const std::string& Playback::peer_name() const {
    return current_->peers.empty()?current_->peer:current_->peers.at(focus_?focus_-1:0).name;
}

void Playback::refresh(bool discontinuity) {
    const auto& a=current_->main;
    const auto& b=comparison();
    const auto local=a.at(ms_);
    target_=local.target;
    sample_street(street_,current_->street,ms_);
    const auto other=b.at(ms_);
    const bool both=comparing() && (current_->peer.empty() || b.covers(ms_));
    const auto vehicle=current_->peers.empty()?current_->vehicle:current_->peers.at(focus_?focus_-1:0).vehicle;
    pose(rider_,focus_ && both?vehicle:current_->vehicle,focus_ && both ? other : local);
    shown_sky_=local.sky ? local.sky : current_->sky;
    scene_=local.scene;
    traffic_=local.traffic;
    brake_pitch_=focus_ && both?other.brake_pitch:local.brake_pitch;
    if (both) ghost_=focus_?as_ghost(local,current_->vehicle):as_ghost(other,vehicle);
    else ghost_.reset();
    opponents_.clear();
    auto append=[&](const GhostPose& g,const std::string& name,const std::string& paint,SkinPtr skin,int seat,
                    std::uint64_t track){
        auto& p=opponents_.emplace_back();
        static_cast<GhostPose&>(p)=g;
        p.name=name;p.paint=paint;p.skin=skin;p.seat=seat;
        p.display_track=track;
    };
    if(switched() && !current_->peers.empty())
        append(*ghost_,"本次",current_->paint,current_->skin,-1,0);
    for(const auto& p:current_->peers)
        if(&p!=selected_peer() && p.track.covers(ms_))
            append(as_ghost(p.track.at(ms_),p.vehicle),p.name,p.paint,p.skin,p.seat,
                   1+(&p-current_->peers.data()));
    int shot=-1;
    if (roadside_) {
        const int shots=std::max(1,int(std::round(duration_ms()/3800)));
        const double length=duration_ms()/shots;
        shot=std::min(shots-1,int(ms_/length));
        side_=shot%2 ? -1 : 1;
        pose(anchor_,rider_.vehicle,(switched() ? b : a).at((shot+.55)*length));
    }
    // A selected peer may drop out and reappear without a button press.
    const auto shown=switched() ? focus_ : 0;
    if (discontinuity || shown!=shown_focus_ || shot!=shown_shot_) ++view_generation_;
    shown_focus_=shown;
    shown_shot_=shot;
}

std::optional<double> Playback::gap_ms() const {
    if (!comparing()) return {};
    const auto& a=current_->main.splits;
    const auto& b=comparison().splits;
    if (a.empty() || a.size()!=b.size()) return {};
    const auto i=size_t(std::lower_bound(a.begin(),a.end(),ms_)-a.begin());
    if (i>=a.size()) return a.back()-b.back();
    const double from=i?a[i-1]:0., ref=i?b[i-1]:0.;
    return ms_-mix(ref,b[i],clamp((ms_-from)/std::max(1.,a[i]-from),0.,1.));
}

// Publish complete files only, one per map
// and activity. An unreadable save never replaces a current in-memory ride.
namespace {
using J=JsonValue;
void require(bool condition) {
    if (!condition) throw std::runtime_error("Invalid ride recording");
}

fs::path path_for(const std::string& root,const std::string& campus,const char* type) {
    require(!campus.empty() && campus.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_@-")==std::string::npos);
    return fs::path(root)/"playback"/(campus+"_"+type+".jsonl");
}

void write_track(std::ostream& out,const PlaybackTrack& t) {
    out<<'['<<t.frames.size();
    for (double ms:t.splits) out<<','<<ms;
    out<<"]\n";
    for (const auto& f:t.frames) {
        out<<'['<<f.ms<<','<<f.scene<<','<<f.traffic<<','<<f.position.x<<','<<f.position.y<<','<<f.position.z
           <<','<<f.heading<<','<<f.speed<<','<<f.steering<<','<<f.travel<<','<<f.lean<<','<<f.pitch
           <<','<<f.stand<<','<<f.tuck<<','<<f.pedal<<','<<f.front<<','<<f.rear<<','<<f.brake_pitch
           <<','<<f.yaw<<','<<f.slide<<','<<int(f.disconnected)<<','<<f.foot;
        if (f.sky) {
            const auto& s=*f.sky;
            out<<','<<s.minute<<','<<s.cloud<<','<<s.mist<<','<<s.rain<<','<<s.wet
               <<','<<s.wind.x<<','<<s.wind.z<<','<<int(s.heavy);
        }
        out<<','<<f.crash<<','<<f.roll<<','<<f.impact<<','<<f.air_pitch<<','<<f.air_yaw<<','<<f.lift;
        if (f.target) out<<','<<f.target->x<<','<<f.target->y<<','<<f.target->z;
        out<<"]\n";
    }
}

J read_line(std::istream& in,size_t limit) {
    std::string line;
    require(bool(std::getline(in,line)) && line.size()<=limit);
    return parse_json(line);
}

// Integer millimetres and unit vectors keep local traffic bounded by the
// same 16 MiB archive limit. Preserve the rider timeline on long rides.
void write_street(std::ostream& out,const std::vector<PlaybackStreet>& samples,size_t step) {
    const auto count=(samples.size()+step-1)/step;
    out<<'['<<count<<"]\n";
    for (size_t i=0;i<samples.size();i+=step) {
        const auto& frame=samples[i];
        out<<'['<<frame.ms;
        for (const auto& obj:frame.objects) {
            out<<','<<obj.id<<','<<obj.model<<','<<std::lround(obj.opacity*1000);
            for (const auto v:{obj.position,obj.axes.x,obj.axes.y})
                for (double n:{v.x,v.y,v.z}) out<<','<<std::llround(n*1000);
        }
        out<<"]\n";
    }
}

void read_street(std::istream& in,PlaybackRecord& record) {
    const auto meta=read_line(in,32);
    require(meta.as_array().size()==1);
    const auto count=meta.as_array().front().as_int();
    require(count>=0 && count<=int(max_frames));
    auto& frames=record.street;
    frames.reserve(count);
    for (int i=0;i<count;++i) {
        const auto row=read_line(in,4096);
        const auto& a=row.as_array();
        require(!a.empty() && a.size()<=1+street_limit*12 && a.size()%12==1);
        const double ms=a.front().as_number();
        require(ms>=0 && ms<=record.main.duration()+.001 && (frames.empty() || ms>frames.back().ms));
        auto& frame=frames.emplace_back(PlaybackStreet{ms,{}});
        frame.objects.reserve(a.size()/12);
        for (size_t k=1;k<a.size();k+=12) {
            const int id=a[k].as_int(),model=a[k+1].as_int(),alpha=a[k+2].as_int();
            require(id>=0 && id<1000000 && model>=-4 && model<65536 && alpha>=0 && alpha<=1000);
            auto vec=[&](size_t j) {
                return Vec3{a[j].as_int()*.001,a[j+1].as_int()*.001,a[j+2].as_int()*.001};
            };
            auto p=vec(k+3),x=vec(k+6),y=vec(k+9);
            require(rigid::norm2(p)<2.1e12 && std::abs(rigid::norm2(x)-1)<.01 &&
                    std::abs(rigid::norm2(y)-1)<.01 && std::abs(rigid::dot(x,y))<.01);
            frame.objects.push_back({id,model,p,{x,y,rigid::cross(x,y)},alpha*.001});
        }
    }
}

PlaybackTrack read_track(std::istream& in,int version) {
    const bool legacy=version==1;
    const auto meta=read_line(in,262144);
    const auto& row=meta.as_array();
    require(!row.empty() && row.size()<16384);
    const double n=row[0].as_number();
    require(n>=0 && n<=max_frames && n==std::floor(n));
    PlaybackTrack track;
    for (size_t i=1;i<row.size();++i) track.splits.push_back(row[i].as_number());
    track.frames.reserve(size_t(n));
    for (int i=0;i<n;++i) {
        const auto data=read_line(in,2048);
        const auto& a=data.as_array();
        require(version==4 ? (a.size()==28 || a.size()==31 || a.size()==36 || a.size()==39)
                           : (a.size()==(legacy?21:22) || (version==3 && a.size()==30)));
        auto d=[&](int k) {
            const double x=a[k].as_number();
            require(std::isfinite(x) && std::abs(x)<=1e9);
            return x;
        };
        Frame f{d(0),d(1),d(2),{d(3),d(4),d(5)},d(6),d(7),d(8),d(9),d(10),d(11),d(12),d(13),
                d(14),d(15),d(16),d(17),d(18),d(19),d(20)!=0,legacy?0:d(21)};
        const bool sky=a.size()==30 || a.size()==36 || a.size()==39;
        if (version==4) {
            const int k=sky?30:22;
            f.crash=d(k); f.roll=d(k+1); f.impact=d(k+2);
            f.air_pitch=d(k+3); f.air_yaw=d(k+4); f.lift=d(k+5);
            require(f.crash>=0 && f.crash<=60 && std::abs(f.roll)<=8 && f.impact>=0 && f.impact<=100 &&
                    std::abs(f.air_pitch)<=8 && std::abs(f.air_yaw)<=8 && std::abs(f.lift)<=8);
            if (a.size()==size_t(k+9)) f.target=Vec3{d(k+6),d(k+7),d(k+8)};
        }
        if (sky) {
            require(d(22)>=0 && d(22)<1440 && std::hypot(d(27),d(28))<=20 && (d(29)==0 || d(29)==1));
            for(int k=23;k<=26;++k) require(d(k)>=0 && d(k)<=1);
            f.sky=SkySample{d(22),float(d(23)),float(d(24)),float(d(25)),float(d(26)),{d(27),d(28)},d(29)!=0};
        }
        require(f.ms>=0 && (!i || f.ms>track.duration()) && std::abs(f.position.x)<1e6 &&
                std::abs(f.position.z)<1e6 && std::abs(f.position.y)<1e5 && std::abs(f.speed)<1000);
        track.frames.push_back(f);
    }
    require(track.splits.empty() || valid_split_times(track.splits,track.duration()));
    return track;
}

// Archives are inspected without loading any assets. Only after checking
// the bound map can a local or imported recording opt in to traffic.
void restore_traffic(PlaybackFile& file,const std::string& campus,const std::string& revision) {
    auto local=installed_map(campus,revision);
    if (!file.map_hash.empty() || (local && local->schema==3))
        require(local && file.campus==campus && file.record.revision==revision && file.map_hash==local->hash);
    if (file.traffic_plan.empty() || file.campus!=campus || file.record.revision!=revision) return;
    try {
        if (!fs::is_regular_file("assets/traffic/vehicles.fzms")) return;
        auto traffic=std::make_shared<TrafficSystem>();
        if (local) {
            if (!local->desc.traffic) return;
            *traffic=*local->desc.traffic;
        } else {
            if (!fs::is_regular_file("assets/traffic/"+campus+".json")) return;
            traffic->load("assets/traffic",campus);
        }
        if (traffic->restore_race(file.traffic_plan)) file.record.traffic=std::move(traffic);
    } catch (const std::exception&) {
        // An incompatible traffic pack must not invalidate the rider track.
    }
}
} // namespace

#include "playback_legacy.inl"

bool Playback::save(const PlaybackRecord& rec,const char* type) {
    if (root_.empty()) return false;
    try {
        require(!protected_.contains(type));
        const auto name=std::string(type)+(versioned_.contains(type)?"_v4":"");
        const auto path=path_for(root_,map_stem(campus_,revision_),name.c_str());
        if (manual_file(type)) require(!fs::exists(path));
        fs::create_directories(path.parent_path());
        J parts=J::make_array();
        for (int i=0;i<5;++i) {
            parts.arr_val.push_back(J::make_string(rec.parts.slot(i)));
        }
        auto header=J::make_object({
            {"version",J::make_number(4)},{"finish",J::make_string(rec.finish)},{"campus",J::make_string(campus_)},{"kind",J::make_string(type)},
            {"opponents",J::make_number(rec.peers.size())},
            {"revision",J::make_string(rec.revision)},{"title",J::make_string(rec.title)},
            {"vehicle",J::make_string(vehicle_id_name(rec.vehicle))},{"paint",J::make_string(rec.paint)},
            {"minute",J::make_number(rec.sky ? rec.sky->minute : -1)},
            {"cloud",J::make_number(rec.sky ? rec.sky->cloud : 0)},
            {"mist",J::make_number(rec.sky ? rec.sky->mist : 0)},
            {"rainfall",J::make_number(rec.sky ? rec.sky->rain : 0)},
            {"wet",J::make_number(rec.sky ? rec.sky->wet : 0)},
            {"windX",J::make_number(rec.sky ? rec.sky->wind.x : 0)},
            {"windZ",J::make_number(rec.sky ? rec.sky->wind.z : 0)},
            {"weather",J::make_number(int(rec.weather))},{"peer",J::make_string(rec.peer)},
            {"tuning",write_tuning(rec.tuning)},{"look",write_style(rec.look,rec.vehicle)},{"parts",parts},{"skin",J::make_string(rec.skin ? rec.skin->json:"")}
        });
        if (auto local=installed_map(campus_,revision_))
            header.set("mapHash",J::make_string(local->hash));
        const auto base=to_json_string(header);
        require(base.size()<=header_limit);
        std::string extended;
        if (rec.traffic && rec.traffic->dynamic()) {
            auto plan=rec.traffic->race_record();
            if (!plan.empty() && plan.size()<=traffic_limit) {
                header.set("trafficPlan",J::make_string(std::move(plan)));
                extended=to_json_string(header);
            }
        }
        auto write=[&](const std::string& line,size_t step) {
            AtomicFile file(path);
            auto& out=file.stream();
            require(bool(out));
            out.imbue(std::locale::classic());
            out<<line<<'\n'<<std::setprecision(17);
            write_track(out,rec.main);
            write_track(out,rec.reference);
            for(const auto& p:rec.peers) {
                out<<to_json_string(J::make_object({
                    {"name",J::make_string(p.name)},{"paint",J::make_string(p.paint)},
                    {"vehicle",J::make_string(vehicle_id_name(p.vehicle))},{"seat",J::make_number(p.seat)},
                    {"skin",J::make_string(p.skin?p.skin->json:"")}
                }))<<'\n';
                write_track(out,p.track);
            }
            write_street(out,rec.street,step);
            const auto size=out.tellp();
            require(bool(out) && size>=std::streampos(0));
            if(size>=std::streampos(file_limit)) return false;
            require(file.commit());
            return true;
        };
        const auto& line=extended.empty() || extended.size()>header_limit ? base : extended;
        for (size_t step=1;!write(line,step);step*=2) require(step<rec.street.size());
        if (unsaved_.erase(type) && unsaved_.empty()) warning_.clear();
        return true;
    } catch (const std::exception&) {
        unsaved_.insert(type);
        warning_="无法写入回放文件，本次骑行仍可查看。";
        return false;
    }
}

namespace {
bool known_kind(std::string_view kind) {
    return kind=="timed" || kind=="delivery" || kind=="courier" || kind=="pursuit" || manual_file(kind) ||
        std::find(std::begin(chase_files),std::end(chase_files),kind)!=std::end(chase_files);
}
} // namespace

fs::path Playback::share_path(const std::string& kind) const {
    if(root_.empty() || !known_kind(kind) || unsaved_.contains(kind) || protected_.contains(kind)) return {};
    if (manual_file(kind)) return path_for(root_,map_stem(campus_,revision_),kind.c_str());
    const auto name=kind+(versioned_.contains(kind)?"_v4":"");
    auto path=path_for(root_,map_stem(campus_,revision_),name.c_str());
    if (versioned_.contains(kind) && !fs::exists(path)) return path_for(root_,map_stem(campus_,revision_),kind.c_str());
    return path;
}

PlaybackFile read_playback(const fs::path& path) {
    require(fs::file_size(path)<file_limit);
    std::ifstream in(path,std::ios::binary);
    const auto header=read_line(in,header_limit);
    const auto version=header.at("version").as_number();
    const auto& campus=header.at("campus").as_string();
    const auto& type=header.at("kind").as_string();
    require((version==1 || version==2 || version==3 || version==4) && !campus.empty() && campus.size()<128 &&
            campus.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos &&
            known_kind(type));
    PlaybackRecord rec;
    rec.revision=header.at("revision").as_string();
    rec.title=header.at("title").as_string();
    rec.paint=header.at("paint").as_string();
    rec.peer=header.at("peer").as_string();
    require(!rec.revision.empty() && rec.title.size()<4096 && rec.peer.size()<4096);
    const auto& vehicle=header.at("vehicle").as_string();
    require(vehicle=="bike" || vehicle=="trail");
    rec.vehicle=parse_vehicle_id(vehicle);
    const double weather=header.at("weather").as_number();
    require(weather>=0 && weather<=3 && weather==std::floor(weather));
    rec.weather=WeatherKind(int(weather));
    const double minute=header.number_or("minute",-1);
    if (minute>=0 && minute<1440) {
        auto unit=[&](const char* field) {
            const auto v=header.number_or(field,0);
            require(v>=0 && v<=1);
            return float(v);
        };
        WindSample wind{header.number_or("windX",0),header.number_or("windZ",0)};
        require(std::hypot(wind.x,wind.z)<=20);
        rec.sky=SkySample{minute,unit("cloud"),unit("mist"),unit("rainfall"),unit("wet"),wind};
    }
    rec.look=read_style(header,{},rec.vehicle);
    rec.tuning=read_tuning(header,rec.vehicle);
    if(const auto* t=header.find("tuning");t && t->is_object() && t->has("assembly")) require(rec.tuning.assembly.has_value());
    const auto& parts=header.at("parts").as_array();
    require(parts.size()==5);
    for (int i=0;i<5;++i) {
        rec.parts.slot(i)=parts[i].as_string();
    }
    if(rec.tuning.assembly) {
        require(resolve_assembly(*rec.tuning.assembly).rideable);
        rec.parts=project_assembly(rec.tuning);
    }
    const auto& skin=header.at("skin").as_string();
    if (!skin.empty()) rec.skin=parse_skin(skin);
    rec.main=read_track(in,int(version));
    rec.reference=read_track(in,int(version));
    if(version==1 && !rec.peer.empty() && !rec.reference.frames.empty()) {
        rec.peers.push_back({-1,rec.peer,"classic",{},rec.vehicle,std::move(rec.reference)});
        rec.reference={};
    } else if(version>=2) {
        const auto count=header.at("opponents").as_number();
        require(count>=0 && count<=3 && count==std::floor(count) && (count>0)==!rec.peer.empty());
        for(int i=0;i<count;++i) {
            const auto data=read_line(in,header_limit);
            auto& p=rec.peers.emplace_back();
            p.name=data.at("name").as_string();
            p.paint=data.at("paint").as_string();
            p.seat=data.at("seat").as_int();
            const auto& id=data.at("vehicle").as_string();
            require((id=="bike" || id=="trail") && !p.name.empty() && p.name.size()<4096);
            p.vehicle=parse_vehicle_id(id);
            const auto& spec=data.at("skin").as_string();
            if(!spec.empty())p.skin=parse_skin(spec);
            p.track=read_track(in,int(version));
            require(!p.track.frames.empty() && p.track.duration()<=rec.main.duration());
        }
    }
    require(rec.main.frames.size()>=2 && rec.main.frames.front().ms==0 && !rec.main.splits.empty());
    if (version==4) read_street(in,rec);
    require(in.peek()==std::char_traits<char>::eof());
    if (rec.peer.empty() && !rec.reference.frames.empty())
        require(rec.reference.splits.size()==rec.main.splits.size() && rec.reference.frames.front().ms==0);
    rec.finish=std::string_view(type)=="timed" ? "已完赛":std::string_view(type)=="delivery" ? "已送达":"本轮结束";
    if (version==4) {
        rec.finish=header.at("finish").as_string();
        require(rec.finish.size()<128);
    }
    PlaybackFile result{campus,type,std::move(rec),{},{},int(version)};
    if (auto hash=header.find("mapHash")) {
        result.map_hash=hash->as_string();
        require(version>=3 && result.map_hash.size()==64 &&
                result.map_hash.find_first_not_of("0123456789abcdef")==std::string::npos);
    }
    if ((version==3 && type=="timed") || version==4) {
        if (auto plan=header.find("trafficPlan"); plan && plan->is_string() && plan->as_string().size()<=traffic_limit)
            result.traffic_plan=plan->as_string();
    }
    return result;
}

void Playback::load(PlaybackRecord& result,const char* type) {
    try {
        auto path=path_for(root_,map_stem(campus_,revision_),type);
        const auto newer=path_for(root_,map_stem(campus_,revision_),(std::string(type)+"_v4").c_str());
        if (!manual_file(type) && fs::exists(newer)) {
            versioned_.insert(type);
            path=newer;
        }
        if (!fs::exists(path)) return;
        auto file=read_playback(path);
        require(file.campus==campus_ && file.kind==type);
        if (path==newer) require(file.version==4 && file.record.revision==revision_);
        if (file.version<4 || file.record.revision!=revision_) versioned_.insert(type);
        restore_traffic(file,campus_,revision_);
        result=std::move(file.record);
    } catch (const std::exception&) {
        protected_.insert(type);
        warning_="有一份回放无法读取，已保留原文件。";
    }
}

} // namespace forzero
