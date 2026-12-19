#include "race/playback.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace forzero {
namespace {
namespace fs = std::filesystem;
using Frame = PlaybackFrame;
constexpr double window_ms=8000, sample_hz=15, minimum_ms=1000;
constexpr size_t max_frames=8200;

double turn(double a,double b,double t) {
    return a+std::atan2(std::sin(b-a),std::cos(b-a))*t;
}

Frame capture(double ms,const Rider& r,double scene,double traffic,double brake) {
    return {ms,scene,traffic,r.position,r.heading,r.speed,r.steering,r.travel,r.lean,
            r.has_terrain_contact?r.terrain_contact.pitch:0.,r.stand,r.tuck,r.pedal_phase,
            r.suspension.front.travel,r.suspension.rear.travel,brake,r.yaw_rate,r.slide_angle};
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
    r.has_suspension=true;
    r.suspension.front.travel=f.front;
    r.suspension.rear.travel=f.rear;
    r.yaw_rate=f.yaw;
    r.slide_angle=f.slide;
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

bool ordered(const std::vector<double>& splits,double duration) {
    return !splits.empty() && std::is_sorted(splits.begin(),splits.end()) &&
        splits.front()>=0 && std::abs(splits.back()-duration)<.001;
}

// Like ghost-replay.js, restore old relative heights only on the original map.
PlaybackTrack reference(const RunRecord& pb, const CustomRoute& route, MapWorldQuery& world) {
    if (pb.route_id!=route.id || pb.campus!=world.campus() || pb.map_revision!=world.map_revision() ||
        pb.map_revision.empty() || pb.samples.size()<2 || pb.samples.size()>max_frames ||
        pb.splits_ms.size()!=route.gates.size() || !ordered(pb.splits_ms,pb.time_ms) ||
        pb.samples.front().t_ms!=0 || std::abs(pb.samples.back().t_ms-pb.time_ms)>.001) return {};
    PlaybackTrack result;
    result.splits=pb.splits_ms;
    for (const auto& s:pb.samples) {
        if ((!result.frames.empty() && result.duration()>=s.t_ms) ||
            std::abs(s.x)>1e6 || std::abs(s.z)>1e6 || std::abs(s.y_rel)>1e4) return {};
        Frame f{};
        f.ms=s.t_ms;
        f.position={s.x,world.ride_elevation(s.x,s.z)+s.y_rel,s.z};
        f.heading=s.heading;
        f.speed=s.speed;
        f.travel=s.travel;
        f.steering=s.steering;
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
    return {ms,lerp(a.scene,b.scene),lerp(a.traffic,b.traffic),
            {lerp(a.position.x,b.position.x),lerp(a.position.y,b.position.y),lerp(a.position.z,b.position.z)},
            turn(a.heading,b.heading,t),lerp(a.speed,b.speed),lerp(a.steering,b.steering),lerp(a.travel,b.travel),
            lerp(a.lean,b.lean),lerp(a.pitch,b.pitch),lerp(a.stand,b.stand),lerp(a.tuck,b.tuck),
            turn(a.pedal,b.pedal,t),lerp(a.front,b.front),lerp(a.rear,b.rear),lerp(a.brake_pitch,b.brake_pitch),
            lerp(a.yaw,b.yaw),lerp(a.slide,b.slide)};
}

void Playback::bind(const std::string& root,const MapWorldQuery& world) {
    *this=Playback{};
    root_=root;
    campus_=world.campus();
    revision_=world.map_revision();
    if (!root.empty()) {
        load(timed_,"timed");
        load(delivery_,"delivery");
    }
}

void Playback::clear_clip() {
    if (current_==&clip_) stop();
    ring_.clear();
    due_=clip_clock_=0;
    clip_={};
}

double Playback::clip_duration() const {
    return ring_.empty()?0.:std::min(window_ms,ring_.back().ms-ring_.front().ms);
}

void Playback::record(double dt,const Rider& r,double scene,double traffic_sec,
                      const TimeTrialSession& trial,const ActivitySession& event,MapWorldQuery& world,
                      const std::string& paint,WeatherKind weather,double brake,const TrafficSystem* traffic,
                      SkinPtr skin,const RivalPose* peer,BikeStyle look,const BikeParts& parts) {
    if (active() || !(dt>0) || !std::isfinite(dt)) return;
    if (campus_!=world.campus() || revision_!=world.map_revision()) bind(trial.save_root(),world);
    auto init=[&](PlaybackRecord& out) {
        out={};
        out.vehicle=r.vehicle;
        out.paint=paint;
        out.revision=revision_;
        out.weather=weather;
        out.skin=skin;
        out.parts=parts;
        out.look=look;
        if (traffic) out.traffic=std::make_shared<TrafficSystem>(*traffic);
    };
    // ride-clip.js counts motion only. Keep the first upright sample after a crash.
    if (!ring_.empty() && (clip_.vehicle!=r.vehicle || clip_.paint!=paint || clip_.weather!=weather ||
        clip_.look!=look || clip_.skin!=skin || clip_.parts!=parts ||
        (traffic && clip_.traffic && traffic->generation()!=clip_.traffic->generation() &&
         trial.phase()!=TrialPhase::Finished))) clear_clip();
    if (std::abs(r.speed)>=.12 || r.crash_time>0 ||
        (!ring_.empty() && (std::abs(ring_.back().speed)>=.12 || std::abs(ring_.back().lean)>=.005))) {
        clip_clock_+=dt*1000;
        if (clip_clock_+.001>=due_) {
            due_+=(std::floor(std::max(0.,clip_clock_-due_)*sample_hz/1000)+1)*1000/sample_hz;
            if (!ring_.empty()) {
                const auto& last=ring_.back();
                if (std::hypot(r.position.x-last.position.x,r.position.z-last.position.z)>
                    5+std::abs(r.speed)*(clip_clock_-last.ms)/1000) clear_clip();
            }
            if (ring_.empty()) {
                init(clip_);
                clip_.title="路边回看";
            }
            ring_.push_back(capture(clip_clock_,r,scene,traffic_sec,brake));
            if (ring_.size()>121) ring_.pop_front();
        }
    }

    const bool delivery=event.fixed_target() &&
        (event.phase()==ActivityPhase::Delivering || event.phase()==ActivityPhase::Delivered);
    const bool finished=delivery ? event.phase()==ActivityPhase::Delivered : trial.phase()==TrialPhase::Finished;
    const Kind kind=delivery ? Kind::Delivery :
        (trial.phase()==TrialPhase::Racing || finished) ? Kind::Timed : Kind::None;
    if (kind==Kind::None) {
        recording_=Kind::None;
        terminal_=false;
        return;
    }
    const double ms=delivery ? event.elapsed_ms() : trial.elapsed_ms();
    if (finished && terminal_ && kind==recording_ && ms==last_ms_) return;
    if (kind!=recording_ || ms<last_ms_ || terminal_) {
        init(attempt_);
        recording_=kind;
        missing_peer_=false;
        last_peer_.reset();
        interval_=112;
        if (delivery) {
            attempt_.title=event.target() ? std::string(event.target()->name) : "定点闪送";
            attempt_.finish="已送达";
        } else {
            attempt_.title=trial.active_route().name;
            attempt_.finish="已完赛";
            if (const auto& old=trial.pb_record(); !peer && old && old->vehicle==r.vehicle && !trial.last_was_new_pb()) {
                attempt_.reference=reference(*old,trial.active_route(),world);
                if (attempt_.reference.frames.empty())
                    warning_="旧成绩 "+elapsed(old->time_ms)+"，缺少匹配的地图或轨迹，未叠加影子。";
            }
        }
        attempt_.main.frames.push_back(capture(0,r,scene,traffic_sec,brake));
    }
    last_ms_=ms;
    terminal_=finished;
    // A network participant may first become visible after the start. Never
    // bridge a missing interval, or stitch a different rider onto their track.
    if (!delivery && peer && attempt_.peer.empty() && attempt_.reference.frames.empty())
        attempt_.peer=peer->name.empty()?"对手":peer->name;
    if (!attempt_.peer.empty() && (!peer || (!peer->name.empty() && peer->name!=attempt_.peer))) {
        auto& ref=attempt_.reference.frames;
        if (last_peer_ && !ref.empty() && ref.size()<max_frames && ref.back().ms<last_peer_->ms)
            ref.push_back(*last_peer_);
        missing_peer_=true;
    } else if (peer && !attempt_.peer.empty()) {
        auto& ref=attempt_.reference.frames;
        Frame f{};
        f.ms=ms;
        f.position=peer->position;
        f.heading=peer->heading;
        f.speed=peer->speed;
        f.steering=peer->steering;
        f.travel=peer->travel;
        last_peer_=f;
        if (ref.empty() || (ms>ref.back().ms && (missing_peer_ || finished || ms-ref.back().ms>=interval_))) {
            f.disconnected=!ref.empty() && (missing_peer_ || jump(ref.back(),f));
            missing_peer_=false;
            if (ref.size()>=max_frames) {
                size_t n=0;
                for (size_t i=0;i<ref.size();i+=2) {
                    if (i && ref[i-1].disconnected) ref[i].disconnected=true;
                    ref[n++]=ref[i];
                }
                ref.resize(n);
            }
            ref.push_back(f);
        }
    }
    auto& frames=attempt_.main.frames;
    if (ms>frames.back().ms && (finished || ms-frames.back().ms>=interval_)) {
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
        auto f=capture(ms,r,scene,traffic_sec,brake);
        f.disconnected=jump(frames.back(),f);
        frames.push_back(f);
    }
    if (!finished || frames.size()<2) return;
    if (delivery) {
        attempt_.main.splits={ms};
        delivery_=std::move(attempt_);
        save(delivery_,"delivery");
    } else if (trial.last_record()) {
        attempt_.main.splits=trial.last_record()->splits_ms;
        timed_=std::move(attempt_);
        save(timed_,"timed");
    }
}

JourneyPage Playback::menu() const {
    JourneyPage page{"骑行回放","当前地图的最近记录",warning_};
    auto add=[&](const PlaybackRecord& rec,const char* name,const char* id) {
        if (rec.main.frames.empty()) return;
        const bool match=rec.revision==revision_;
        std::string details=elapsed(rec.main.duration());
        if (!match) {
            details+="  地图版本不同";
            for (double t:rec.main.splits) details+="  "+elapsed(t);
            page.rows.push_back({std::string(name)+"  "+rec.title+"\n"+details,{},id,false});
        } else {
            details+=rec.vehicle==VehicleId::Trail?"  摩托车":"  自行车";
            if (!rec.reference.frames.empty()) details+=rec.peer.empty()?"  可与原最佳对比":"  对手 "+rec.peer;
            page.rows.push_back({std::string(name)+"  "+rec.title,details,id});
        }
    };
    add(timed_,"计时","timed");
    add(delivery_,"闪送","delivery");
    const bool ready=clip_duration()>=minimum_ms;
    page.rows.push_back({"路边回看",ready ? "最近 "+elapsed(clip_duration()) : "骑行一秒后可用","clip",ready});
    if (page.rows.size()==1) page.body+="完成计时或定点闪送后，可在这里查看走线。";
    return page;
}

bool Playback::open(const std::string& id) {
    if (active()) return false;
    if (id=="clip" && clip_duration()>=minimum_ms) {
        auto& track=clip_.main;
        track.frames.assign(ring_.begin(),ring_.end());
        const double first=std::max(track.frames.front().ms,track.duration()-window_ms);
        const auto head=track.at(first);
        auto it=std::upper_bound(track.frames.begin(),track.frames.end(),first,
                                 [](double t,const Frame& f){return t<f.ms;});
        if (it!=track.frames.begin()) track.frames.erase(track.frames.begin(),it-1);
        track.frames.front()=head;
        for (auto& f:track.frames) f.ms-=first;
        current_=&clip_;
    } else {
        const auto* rec=id=="timed"?&timed_:id=="delivery"?&delivery_:nullptr;
        if (!rec || rec->main.frames.empty() || rec->revision!=revision_) return false;
        current_=rec;
    }
    ms_=0;
    rate_=0;
    playing_=true;
    switched_=map_=false;
    roadside_=current_==&clip_;
    refresh();
    return true;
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
    ms_=clamp(fraction,0.,1.)*duration_ms();
    playing_=false;
    refresh();
}

void Playback::command(PlaybackCommand action) {
    if (!active()) return;
    using C=PlaybackCommand;
    const auto& splits=current_->main.splits;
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
    case C::Switch: if (comparing()) switched_=!switched_; break;
    case C::Map: map_=!map_; break;
    case C::Camera: roadside_=!roadside_; map_=false; break;
    }
    refresh();
}

void Playback::refresh() {
    const auto& a=current_->main;
    const auto& b=current_->reference;
    const auto local=a.at(ms_);
    const auto other=b.at(ms_);
    const bool both=comparing() && (current_->peer.empty() || b.covers(ms_));
    pose(rider_,current_->vehicle,switched_ && both ? other : local);
    scene_=local.scene;
    traffic_=local.traffic;
    brake_pitch_=switched_ && both?other.brake_pitch:local.brake_pitch;
    if (both) {
        const auto& g=switched_ ? local : other;
        ghost_=GhostPose{g.position,g.heading,g.speed,g.travel,g.steering,current_->vehicle};
    } else ghost_.reset();
    if (roadside_) {
        const int shots=std::max(1,int(std::round(duration_ms()/3800)));
        const double length=duration_ms()/shots;
        const int index=std::min(shots-1,int(ms_/length));
        side_=index%2 ? -1 : 1;
        pose(anchor_,current_->vehicle,(switched() ? b : a).at((index+.55)*length));
    }
}

std::optional<double> Playback::gap_ms() const {
    if (!comparing()) return {};
    const auto& a=current_->main.splits;
    const auto& b=current_->reference.splits;
    if (a.empty() || a.size()!=b.size()) return {};
    const auto i=size_t(std::lower_bound(a.begin(),a.end(),ms_)-a.begin());
    if (i>=a.size()) return a.back()-b.back();
    const double from=i?a[i-1]:0., ref=i?b[i-1]:0.;
    return ms_-mix(ref,b[i],clamp((ms_-from)/std::max(1.,a[i]-from),0.,1.));
}

// Keep the rolling clip in memory. Publish complete files only, one per map
// and activity. An unreadable save never replaces a current in-memory ride.
namespace {
using J=JsonValue;
void require(bool condition) {
    if (!condition) throw std::runtime_error("Invalid ride recording");
}

fs::path path_for(const std::string& root,const std::string& campus,const char* type) {
    require(!campus.empty() && campus.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos);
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
           <<','<<f.yaw<<','<<f.slide<<','<<int(f.disconnected)<<"]\n";
    }
}

J read_line(std::istream& in,size_t limit) {
    std::string line;
    require(bool(std::getline(in,line)) && line.size()<=limit);
    return parse_json(line);
}

PlaybackTrack read_track(std::istream& in) {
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
        require(a.size()==21);
        auto d=[&](int k) {
            const double x=a[k].as_number();
            require(std::isfinite(x) && std::abs(x)<=1e9);
            return x;
        };
        Frame f{d(0),d(1),d(2),{d(3),d(4),d(5)},d(6),d(7),d(8),d(9),d(10),d(11),d(12),d(13),
                d(14),d(15),d(16),d(17),d(18),d(19),d(20)!=0};
        require(f.ms>=0 && (!i || f.ms>track.duration()) && std::abs(f.position.x)<1e6 &&
                std::abs(f.position.z)<1e6 && std::abs(f.position.y)<1e5 && std::abs(f.speed)<1000);
        track.frames.push_back(f);
    }
    require(track.splits.empty() || ordered(track.splits,track.duration()));
    return track;
}
} // namespace

void Playback::save(const PlaybackRecord& rec,const char* type) {
    if (root_.empty()) return;
    try {
        const auto path=path_for(root_,campus_,type);
        fs::create_directories(path.parent_path());
        auto temp=path;
        temp+=".tmp";
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        out.imbue(std::locale::classic());
        J parts=J::make_array();
        for (int i=0;i<5;++i) {
            parts.arr_val.push_back(J::make_string(rec.parts.slot(i)));
        }
        const auto header=J::make_object({
            {"version",J::make_number(1)},{"campus",J::make_string(campus_)},{"kind",J::make_string(type)},
            {"revision",J::make_string(rec.revision)},{"title",J::make_string(rec.title)},
            {"vehicle",J::make_string(vehicle_id_name(rec.vehicle))},{"paint",J::make_string(rec.paint)},
            {"weather",J::make_number(int(rec.weather))},{"peer",J::make_string(rec.peer)},
            {"look",write_style(rec.look)},{"parts",parts},{"skin",J::make_string(rec.skin ? rec.skin->json:"")}
        });
        out<<to_json_string(header)<<'\n'<<std::setprecision(17);
        write_track(out,rec.main);
        write_track(out,rec.reference);
        out.close();
        require(bool(out));
        fs::rename(temp,path);
    } catch (const std::exception&) {
        warning_="无法写入回放文件，本次骑行仍可查看。";
    }
}

void Playback::load(PlaybackRecord& result,const char* type) {
    try {
        const auto path=path_for(root_,campus_,type);
        if (!fs::exists(path)) return;
        require(fs::file_size(path)<16*1024*1024);
        std::ifstream in(path,std::ios::binary);
        const auto header=read_line(in,524288);
        require(header.at("version").as_number()==1 && header.at("campus").as_string()==campus_ &&
                header.at("kind").as_string()==type);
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
        rec.look=read_style(header);
        const auto& parts=header.at("parts").as_array();
        require(parts.size()==5);
        for (int i=0;i<5;++i) {
            rec.parts.slot(i)=parts[i].as_string();
        }
        const auto& skin=header.at("skin").as_string();
        if (!skin.empty()) rec.skin=parse_skin(skin);
        rec.main=read_track(in);
        rec.reference=read_track(in);
        require(rec.main.frames.size()>=2 && rec.main.frames.front().ms==0 && !rec.main.splits.empty());
        require(in.peek()==std::char_traits<char>::eof());
        if (rec.peer.empty() && !rec.reference.frames.empty())
            require(rec.reference.splits.size()==rec.main.splits.size() && rec.reference.frames.front().ms==0);
        rec.finish=std::string_view(type)=="timed" ? "已完赛":"已送达";
        result=std::move(rec);
    } catch (const std::exception&) {
        warning_="有一份回放无法读取，已保留原文件。";
    }
}

} // namespace forzero
