#include "online/friends_transport.hpp"
#include "online/friends.hpp"
#include "online/cruise_frame.hpp"
#include "race/tuning_io.hpp"
#include "world/map_library.hpp"
#include "world/map_limits.hpp"
#include <future>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <istream>
#include <limits>
#include <optional>
#include <random>
#include <sstream>
#include <string_view>
#include <tuple>
#include <utility>

namespace forzero {
namespace {
using namespace std::chrono_literals;
using std::string;
using std::to_string;
using Time = FriendsTime;

inline double ms(Time t, Time first) {
    return std::chrono::duration<double,std::milli>(t-first).count();
}

// Local-network IPv4 check matching RFC1918, loopback, and link-local ranges.
bool parse_local_ipv4(std::string_view ip) {
    std::uint32_t value=0;
    size_t pos=0;
    for (int part=0;part<4;++part) {
        if (pos>=ip.size()) return false;
        const size_t dot=ip.find('.',pos);
        if ((part<3)!=(dot!=std::string_view::npos)) return false;
        const auto seg=ip.substr(pos,dot==std::string_view::npos?ip.size()-pos:dot-pos);
        if (seg.empty() || seg.size()>3 || (seg.size()>1 && seg.front()=='0')) return false;
        int octet=0;
        const auto [ptr,ec]=std::from_chars(seg.data(),seg.data()+seg.size(),octet);
        if (ec!=std::errc{} || ptr!=seg.data()+seg.size() || octet<0 || octet>255) return false;
        value=(value<<8)|std::uint32_t(octet);
        pos=dot==std::string_view::npos?ip.size():dot+1;
    }
    return (value>>24)==127 || (value>>24)==10 || (value>>20)==0xac1 ||
        (value>>16)==0xc0a8 || (value>>16)==0xa9fe;
}

struct Endpoint {
    string ip;
    std::uint16_t port=0;
    string code;
    bool speed=false;

    bool set(const string& host_ip, int p) {
        if (p<0 || p>65535 || !parse_local_ipv4(host_ip)) return false;
        ip=host_ip;
        port=static_cast<std::uint16_t>(p);
        return true;
    }
    bool parse(string s) {
        while (!s.empty() && (s.back()=='\r' || s.back()=='\n' || s.back()==' ')) s.pop_back();
        speed=s.starts_with("FZ2-C4 ");
        if ((!speed && !s.starts_with("FZ2-4 ")) || s.size()>64) return false;
        const std::size_t first=speed?7:6;
        auto split=s.find(':',first), hash=s.find('#',split);
        if (split==s.npos || hash==s.npos || hash+9!=s.size()) return false;
        code=s.substr(hash+1);
        int p=0;
        auto [ptr,error]=std::from_chars(s.data()+split+1,s.data()+hash,p);
        return error==std::errc{} && ptr==s.data()+hash && p>=1024 && p<=65535
            && code.find_first_not_of("ABCDEFGHJKLMNPQRSTUVWXYZ23456789")==code.npos
            && set(s.substr(first,split-first),p);
    }
    string text() const {
        return (speed?"FZ2-C4 ":"FZ2-4 ")+ip+":"+to_string(port)+"#"+code;
    }
};

// A visitor explicitly asks for each piece. A slow reader never makes the
// host queue a whole map, and leaving the room stops the requests.
constexpr size_t map_chunk=48*1024;
struct MapDownload {
    string id,revision,hash,text;
    size_t bytes=0;
    Time progress{};
    string status() const {
        return "正在接收地图  "+to_string(text.size()*100/bytes)+"%  "+
            to_string(text.size()/1024)+" KiB，共 "+to_string((bytes+1023)/1024)+" KiB";
    }
};

struct Link {
    // A single compact, validated skin spec per seat before a race.
    static constexpr size_t skin_line=131072+16, map_line=map_chunk+32,
                            flow_line=CruiseFrame::limit*2+512,
                            max_queue=4*skin_line+map_line+65536+flow_line;
    std::unique_ptr<FriendsConnection> conn;
    int seat=-1;
    bool connecting=false,waiting_map=false,draining=false,pack2=false,resuming=false;
    size_t sent_map=0;
    Time map_progress{};
    string rx,tx;
    Time last{};

    Link(std::unique_ptr<FriendsConnection> c, bool is_connecting, Time created)
        : conn(std::move(c)), connecting(is_connecting), last(created) {}

    void reset() { conn.reset(); }

    bool connected() {
        if (!connecting) return true;
        if (!conn) return false;
        const auto status=conn->poll_connect();
        if (status==FriendsConnection::ConnectStatus::Failed) return false;
        if (status==FriendsConnection::ConnectStatus::Connected) connecting=false;
        return true;
    }
    void queue(const string& line, bool pose=false) {
        if (pose && tx.size()>=4096) return;
        if (tx.size()<max_queue) tx+=line+'\n';
    }
    bool flush() {
        if (!conn || tx.size()>=max_queue) return false;
        if (connecting || tx.empty()) return true;
        size_t written=0;
        const auto status=conn->send_bytes(tx.data(),tx.size(),written);
        if (status==FriendsConnection::IoStatus::WouldBlock) return true;
        if (status==FriendsConnection::IoStatus::Closed || written==0) return false;
        tx.erase(0,written);
        return true;
    }
    // A nonblocking close with unread incoming poses can reset the connection
    // before the other end sees LEAVE/CLOSE. Deliver queued control messages,
    // then let the receiver reach EOF without blocking the render thread.
    bool drain(Time now) {
        if (!conn || ms(now,last)>1500 || !flush()) return true;
        if (!draining && tx.empty()) {
            conn->shutdown_write();
            draining=true;
        }
        char discard[4096];
        size_t read=0;
        return conn->recv_bytes(discard,sizeof(discard),read)==FriendsConnection::IoStatus::Closed;
    }
    template<class F> bool pump(Time now,F handle) {
        if (!conn || ms(now,last)>(seat<0 ? 8000 : 15000) || !connected()) return false;
        if (connecting) return true;
        char buffer[65536];
        size_t n=0;
        const auto status=conn->recv_bytes(buffer,sizeof(buffer),n);
        if (status==FriendsConnection::IoStatus::Closed) return false;
        if (status==FriendsConnection::IoStatus::Ok && n>0) rx.append(buffer,n);
        if (rx.size()>(rx.starts_with("FLOW ")?flow_line:skin_line)+sizeof(buffer)) return false;
        for (int count=0;count<64;++count) {
            // Reject the old, potentially very long, one-line package before
            // waiting for its body or applying the generic frame-size check.
            if(rx.starts_with("PACK ")) {handle("PACK");return false;}
            auto end=rx.find('\n');
            if (end==rx.npos) break;
            if (end>(rx.starts_with("FLOW ")?flow_line:rx.starts_with("SKIN ")?skin_line:rx.starts_with("PART2 ")?map_line:
                     rx.starts_with("RESULT-C1 ")?65536:16384) || !handle(rx.substr(0,end))) return false;
            rx.erase(0,end+1);
            last=now;
        }
        return flush();
    }
};

// FORZERO-6 src/data/district-scenes.cjs, district-rules.cjs (revision 1).
struct DistrictZone {
    const char *id,*name;
    double x,z,radius;
};
struct DistrictScene {
    const char *map,*revision,*course;
    double x,z,heading;
    std::array<DistrictZone,4> zones; // Trigger pair, then exit pair.
};
constexpr DistrictScene districts[]={
    {"shunde2","2.6.6fork-b7","shunde2-lake",0,-14,-3.141592653589793,{{
        {"1","栖霭西堤弯",-108,106,10},
        {"2","槿港引道",210,13,10},
        {"A","苇汐桥口",399,90,10},
        {"B","栖霭西堤北口",-78,285,10},
    }}},
    {"gdut","gdut-1","tuanknot",381.6,6.36,0,{{
        {"1","教学中路",468.52,-114.48,9},
        {"2","勤奋广场南路",468.52,89.04,9},
        {"A","教学西廊",235.32,-114.48,9},
        {"B","工学三号馆",610.56,169.6,9},
    }}},
    {"zzu","zzu-1","heyuan",62.1,4.05,-1.5707963267948966,{{
        {"1","毓秀路",66.15,-87.75,9},
        {"2","元和广场",178.2,12.15,9},
        {"A","岁寒桥",-85.05,-183.6,9},
        {"B","凌波桥东",-109.35,101.25,9},
    }}},
    {"whut","whut-1","lake-ring",399.84,-10.88,0.16,{{
        {"1","鉴湖东门",497.76,5.44,9},
        {"2","鉴湖站",242.08,-35.36,9},
        {"A","北院球场",380.8,-227.12,10},
        {"B","鉴湖大门",365.84,121.04,9},
    }}},
    {"yuehai","yuehai-p6","wenshan",-61.9,33.7,2.99,{{
        {"1","文山湖北岸",-175.3,49.5,10},
        {"2","南馆东路口",49.2,12.8,10},
        {"A","杜鹃山西坡",-109.4,165.5,10},
        {"B","汇智楼东",153.3,-24.7,10},
    }}},
    {"bloomsbury","bloomsbury-p8","quad",25.8,170.2,-0.584,{{
        {"1","UCL 主门",-107,-27.6,10},
        {"2","戈登广场",125.2,10.4,10},
        {"A","亨特利街",-116.3,114,10},
        {"B","马利特街",123.5,188.5,10},
    }}},
};
const DistrictScene* district_scene(std::string_view map,std::string_view revision) {
    for (const auto& d:districts) if (d.map==map && d.revision==revision) return &d;
    return nullptr;
}
constexpr int district_lead=4000,district_limit=85000,clue_ms=3000;
constexpr double reveal_distance=28,catch_distance=3.2;
struct DistrictRound {
    int runner=-1,trigger=-1,at=0,exit=-1,winner=-1;
    bool sample(const DistrictScene& scene,double x,double z,int t) {
        if (t<0 || t>=district_limit || exit>=0) return false;
        const int first=trigger<0?0:2;
        for (int i=first;i<first+2;++i) {
            const auto& zone=scene.zones[i];
            if (std::hypot(x-zone.x,z-zone.z)>zone.radius) continue;
            if (i<2) { trigger=i; at=t; }
            else exit=i;
            return true;
        }
        return false;
    }
};

// FORZERO-6 src/data/shared-rules.cjs, src/data/tuning-190.cjs.
constexpr int capacity=4, head_start_ms=6000, duration_ms=120000;
constexpr int cloak_ms=4500, cooldown_ms=22000, fresh_ms=650;
enum Phase { Lobby, Race, Between, Done, Tuning };
enum Format { Single, BestOfThree, League, Blind, Chase, District };
constexpr int rounds[]={1,3,5,3,3,2};
constexpr const char* formats[]={"单场决胜","三局两胜","五轮积分赛","盲盒随机","多人捉人","街区捉人"};

static_assert(FriendsRoom::kCapacity==capacity);
static_assert(FriendsRoom::kChaseRounds==rounds[Chase]);
static_assert(FriendsRoom::kDistrictRounds==rounds[District]);
static_assert(FriendsRoom::kChaseDurationMs==duration_ms);
static_assert(FriendsRoom::kDistrictDurationMs==district_limit);

// Bank and posture affect collision clearance. All eight fields are mandatory.
bool read_motion(std::istream& in,GhostMotion& m) {
    if (!in) return false;
    m={};
    if (!(in>>m.lean>>m.pitch>>m.stand>>m.tuck>>m.pedal>>m.front>>m.rear>>m.foot)) return false;
    return (in.eof() || (in>>std::ws).eof()) && std::abs(m.lean)<=4 && std::abs(m.pitch)<=4 &&
        m.stand>=0 && m.stand<=1 && m.tuck>=0 && m.tuck<=1 && std::abs(m.pedal)<=7 &&
        std::abs(m.front)<=1 && std::abs(m.rear)<=1 && m.foot>=0 && m.foot<=1;
}

struct Player {
    bool here=false,ready=false,stock=false,offline=false;
    int cloak_start=-1;
    int result=0,wins=0,points=0,finishes=0,total=0;
    BikeParts parts{};
    DrivingTuning tuning{};
    SpeedVerdict speed=SpeedVerdict::Pending;
    double speed_time=0;
};

struct State {
    int version=1,phase=Lobby,format=Single,round=0,traffic=0,mode=0;
    bool collision=false,illegal=false,random_budget=false;
    RideSky sky{};
    int tuning=0,cap=0,hunter=-1;
    int minimum=300,maximum=700,custom=-1;
    int limit() const { return random_budget?cap:custom>=0?custom:budget_class_limit(budget); }
    bool valid_limits() const {
        return minimum>=0 && maximum>=minimum && custom>=-1 &&
            (!random_budget || (phase!=Tuning && phase!=Race) || (cap>=minimum && cap<=maximum));
    }
    BudgetClass budget=BudgetClass::Open;
    VehicleId vehicle=VehicleId::Bike;
    std::array<Player,capacity> players{};
    DistrictRound district{};
    bool tag() const { return format==Chase || format==District; }
    int lead() const { return format==District?district_lead:head_start_ms; }
    int duration() const { return format==District?district_limit:duration_ms; }
    int seconds() const { return tuning?tuning:random_budget?30:0; }
    bool before_tuning() const { return seconds() && (phase==Lobby || phase==Between); }
    bool accepts(const BikeParts& parts,const DrivingTuning& setup={}) const {
        if (!validate_build_projection(vehicle,parts,setup)) return false;
        if (before_tuning()) return true;
        return build_within_limits(vehicle,parts,setup,limit(),illegal);
    }
    int next_hunter() const {
        for (int i=1;i<=capacity;++i)
            if (players[(hunter+i)%capacity].here) return (hunter+i)%capacity;
        return -1;
    }
    int count() const {
        return int(std::count_if(players.begin(),players.end(),[](auto& p){return p.here;}));
    }
    bool online() const {
        return count()>=2 && std::none_of(players.begin(),players.end(),[](auto& p){return p.here && p.offline;});
    }
    bool startable() const {
        return (phase==Lobby || phase==Between || phase==Tuning) && online() &&
            std::all_of(players.begin(),players.end(),[](auto& p) { return !p.here || p.ready; });
    }
    void reset_ready() {
        ++version;
        for (auto& p:players) p.ready=false;
    }
    // At the tuning deadline only riders with an eligible, confirmed build
    // keep their parts. The temporary stock build is never saved to a profile.
    void begin_round() {
        ++version;
        ++round;
        if (tag()) hunter=next_hunter();
        if (format==District) {
            district={};
            district.runner=next_hunter();
        }
        phase=Race;
        for (auto& p:players) {
            p.result=p.here?0:(p.result?-1:0);
            p.speed=SpeedVerdict::Pending;
            p.speed_time=0;
            p.cloak_start=-1;
            p.stock=p.here && (!p.ready || !accepts(p.parts,p.tuning));
            if (p.stock) { p.parts={}; p.tuning={}; p.ready=true; }
        }
    }
    auto score(int i) const {
        auto& p=players[i];
        const bool points=format==League || format==Blind || format==Chase;
        return std::make_tuple(points?p.points:p.wins,points?p.wins:p.points,p.finishes,format==District?0:-p.total);
    }

    // FORZERO-6 server/room-rules.cjs tally and settle. Equal times share rank.
    bool settle_chase(int elapsed) {
        auto& h=players[hunter];
        int caught=0,remaining=0,last=0;
        for (int i=0;i<capacity;++i) if (i!=hunter) {
            auto& p=players[i];
            if (p.result>0) { ++caught; last=std::max(last,p.result); }
            if (p.here && !p.result) ++remaining;
        }
        const bool timeout=elapsed>=duration_ms || h.result<0;
        if (remaining && !timeout) return false;
        if (h.result>=0) {
            h.points+=caught*2;
            if (!timeout && caught) {
                ++h.points; ++h.wins; ++h.finishes;
                h.total+=last;
                h.result=last;
            }
        }
        for (int i=0;i<capacity;++i) if (i!=hunter) {
            auto& p=players[i];
            if (p.result>0) {
                p.points+=p.result>=60000;
                p.total+=p.result;
            } else if (p.here && !p.result) {
                p.points+=3; ++p.wins; ++p.finishes;
                p.result=duration_ms; p.total+=duration_ms;
            }
        }
        phase=round==rounds[Chase] || count()<2 ? Done : Between;
        reset_ready();
        return true;
    }
    // Both riders swap roles after the first leg. A split match stays tied.
    bool settle_district(int elapsed) {
        auto& h=players[hunter];
        auto& r=players[district.runner];
        if (!h.result && !r.result && elapsed<district_limit && district.exit<0) return false;
        const int t=std::clamp(elapsed,1,district_limit);
        district.winner=h.result<0 || district.exit>=0?district.runner:hunter;
        if (!h.result) h.result=t;
        if (r.result>=0) r.result=t;
        auto& winner=players[district.winner];
        ++winner.wins; ++winner.points; ++winner.finishes;
        winner.total+=t;
        phase=round==rounds[District] || count()<2?Done:Between;
        reset_ready();
        return true;
    }
    bool settle(int elapsed) {
        if (phase!=Race) return false;
        if (format==Chase) return settle_chase(elapsed);
        if (format==District) return settle_district(elapsed);
        for (auto& p:players) if (p.here && !p.result) return false;
        int roster=0;
        for (auto& p:players) if (p.here || p.result) ++roster;
        std::array<int,capacity> wins{};
        for (int i=0;i<capacity;++i) {
            auto& p=players[i];
            if (p.result>0) {
                int ahead=0;
                for (auto& other:players) if (other.result>0 && other.result<p.result) ++ahead;
                p.wins+=ahead==0;
                p.points+=roster-ahead;
                ++p.finishes;
                p.total+=p.result;
            }
            wins[i]=p.wins;
        }
        std::sort(wins.begin(),wins.end(),std::greater<>());
        int left=rounds[format]-round;
        phase=(!left || count()<2 || (format==BestOfThree && wins[0]>wins[1]+left)) ? Done : Between;
        reset_ready();
        return true;
    }
};

// FORZERO-6 src/race/chase-contact.js and online-chase.js.
struct ChaseLock {
    int target=-1, sampled=0, held=0;
    bool step(int id,double distance,int now) {
        held=(target==id && id>=0 && now>=sampled && now-sampled<=450)?held+now-sampled:0;
        sampled=now;
        target=id;
        return id>=0 && (distance<=.85 || held>=650);
    }
};

bool clear_sight(MapWorldQuery& world,Vec3 a,Vec3 b,double distance,double reach=3.5) {
    if (distance>reach || std::abs(a.y-b.y)>1.6) return false;
    int steps=std::max(2,int(std::ceil(distance/.7)));
    for (int i=1;i<steps;++i) {
        const double t=double(i)/steps;
        if (world.is_camera_blocked(mix(a.x,b.x,t),mix(a.z,b.z,t),0,mix(a.y,b.y,t)+1.1)) return false;
    }
    return true;
}

// These are the start conditions approved by all riders. Time spent in the
// lobby is separate so a reconnect cannot alter the race's weather or clock.
void write_sky(std::ostream& out,const RideSky& sky) {
    out<<' '<<std::setprecision(17)<<sky.minute<<' '<<sky.day_minutes<<' '<<int(sky.mode)
       <<' '<<sky.phase<<' '<<sky.wind.speed<<' '<<sky.wind.direction<<' '<<sky.wind.gusts;
}

bool read_sky(std::istream& in,RideSky& sky) {
    int mode;
    if (!(in>>sky.minute>>sky.day_minutes>>mode>>sky.phase
          >>sky.wind.speed>>sky.wind.direction>>sky.wind.gusts)) return false;
    if (!(sky.minute>=0 && sky.minute<1440 && sky.phase>=0 && sky.phase<RideSky::period) ||
        std::find(day_lengths.begin(),day_lengths.end(),sky.day_minutes)==day_lengths.end() ||
        mode<0 || mode>=int(sky_names.size()) || sky.wind.speed<0 || sky.wind.speed>15 ||
        sky.wind.direction<0 || sky.wind.direction>=8) return false;
    sky.mode=SkyMode(mode);
    return true;
}

// The receiver recomputes price, legal parts, and rideability. Allow no
// silent fallback to stock gear when decoding another rider's setup.
void write_build(std::ostream& out,const BikeParts& parts,const DrivingTuning& t) {
    for (int i=0;i<5;++i) out<<' '<<parts.slot(i);
    out<<std::setprecision(17);
    for (int i=0;i<4;++i) out<<' '<<t.param(i);
    out<<' '<<(t.rear_tyre.empty()?"-":t.rear_tyre)<<' '<<t.front_brake_share<<' '<<t.drive_ratio;
    if(!t.assembly) { out<<" 0"; return; }
    out<<' '<<t.assembly->items.size()<<' '<<t.assembly->engaged;
    const auto& springs=t.assembly->suspension;
    if(springs[0]!=SpringTrim{} || springs[1]!=SpringTrim{}) {
        out<<" springs";
        for(auto trim:springs) out<<' '<<trim.stiffness<<' '<<trim.damping;
    }
    for (const auto& item:t.assembly->items) out<<' '<<item.mount<<' '<<item.key<<' '<<item.teeth;
}

bool read_build(std::istream& in,const State& room,BikeParts& parts,DrivingTuning& result) {
    DrivingTuning t;
    BikeParts chosen;
    for (int i=0;i<5;++i) if (!(in>>chosen.slot(i))) return false;
    for (int i=0;i<4;++i)
        if (!(in>>t.param(i)) || !(std::abs(t.param(i))<=1)) return false;
    int count;
    if (!(in>>t.rear_tyre>>t.front_brake_share>>t.drive_ratio>>count) ||
        count<0 || count>8+max_sprockets) return false;
    if(t.rear_tyre=="-") t.rear_tyre.clear();
    if (!t.rear_tyre.empty()) {
        auto keys=slot_option_keys(room.vehicle,0);
        if (std::find(keys.begin(),keys.end(),t.rear_tyre)==keys.end()) return false;
    }
    if (t.front_brake_share!=0 && !(t.front_brake_share>=.3 && t.front_brake_share<=.9)) return false;
    if (t.drive_ratio!=0 && !(t.drive_ratio>=1.8832 && t.drive_ratio<=2.3968)) return false;
    if (room.vehicle==VehicleId::Trail && (t.drive_ratio || (!count && (!t.rear_tyre.empty() || t.front_brake_share))))
        return false;
    if (count) {
        auto& kit=t.assembly.emplace();
        kit.vehicle=room.vehicle;
        if (!(in>>kit.engaged)) return false;
        for (int i=0;i<count;++i) {
            auto& item=kit.items.emplace_back();
            if (!(in>>item.mount)) return false;
            if (!i && item.mount=="springs" && room.vehicle==VehicleId::Trail) {
                for(auto& trim:kit.suspension) if(!(in>>trim.stiffness>>trim.damping)) return false;
                if(!(in>>item.mount)) return false;
            }
            if (!(in>>item.key>>item.teeth)) return false;
        }
    }
    if(!room.accepts(chosen,t)) return false;
    parts=std::move(chosen);
    result=std::move(t);
    return true;
}

constexpr double pose_period=1000./15;
constexpr auto grace=15s; // FORZERO-6 server/server.mjs RECONNECT
bool read_budget(string text,State& room) {
    auto amount=[](std::string_view s,int& n) {
        if (s.empty() || s.front()=='-') return false;
        const auto [p,ec]=std::from_chars(s.data(),s.data()+s.size(),n);
        return ec==std::errc{} && p==s.data()+s.size() && n>=0;
    };
    const auto left=text.find_first_not_of(" \t\r\n"),right=text.find_last_not_of(" \t\r\n");
    if (left==string::npos || right-left>=21) return false;
    text=text.substr(left,right-left+1);
    const auto pos=text.find('-');
    int lo,hi;
    if (!amount(text.substr(0,pos),lo)) return false;
    if (pos==string::npos) {
        room.custom=lo;
        room.random_budget=false;
    } else {
        if (!amount(text.substr(pos+1),hi) || hi<lo) return false;
        room.minimum=lo;
        room.maximum=hi;
        room.custom=-1;
        room.random_budget=true;
    }
    room.budget=BudgetClass::Open;
    return true;
}
constexpr const char* densities[]={"关闭","稀疏","标准","高峰"};
constexpr const char* modes[]={"自选","标准","进阶","专业"};
constexpr const char* paints[]={"bay","red","shared","amethyst"};
string name(int id) { return id==0 ? "房主" : "骑手 "+to_string(id+1); }
string seconds(int duration) {
    std::ostringstream s;
    s<<std::fixed<<std::setprecision(3)<<duration/1000.<<" 秒";
    return s.str();
}
string room_code() {
    static constexpr char alphabet[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::random_device random;
    string code;
    for (int i=0;i<8;++i) code+=alphabet[random()%32];
    return code;
}
bool end(std::istringstream& input) {
    return input && (input>>std::ws).eof();
}

struct Track {
    struct Sample { Time at; RivalPose pose; int impacts=0; };
    std::deque<Sample> samples;
    void push(RivalPose& p,Time now,std::uint64_t& next_track) {
        // A released seat, a long gap or a teleport starts a new track.
        // A same-time packet simply replaces the last sample of this one.
        auto track = samples.empty() ? 0 : samples.back().pose.display_track;
        if (!samples.empty()) {
            auto& last=samples.back();
            if (ms(now,last.at)>2000 || std::hypot(p.position.x-last.pose.position.x,p.position.z-last.pose.position.z)>12) {
                samples.clear();
                track = 0;
            } else if (last.at==now) samples.pop_back();
        }
        p.display_track = track ? track : ++next_track;
        samples.push_back({now,p});
        if (samples.size()>12) samples.pop_front();
    }
    bool visible(Time now) const {
        return !samples.empty() && ms(now,samples.back().at)<=2000;
    }
    // Match src/online/room-session.js onlineRiderPoses.
    RivalPose sample(Time now) const {
        const auto target=now-125ms;
        const auto& last=samples.back();
        if (target>=last.at) {
            auto out=last.pose;
            const double distance=out.speed*std::min(.16,ms(target,last.at)/1000);
            out.position.x+=std::cos(out.heading)*distance;
            out.position.z+=std::sin(out.heading)*distance;
            out.travel+=distance;
            return out;
        }
        const auto it=std::find_if(samples.begin(),samples.end(),[&](auto& s){return s.at>=target;});
        if (it==samples.begin()) return it->pose;
        const auto& previous=(it-1)->pose;
        const auto& current=it->pose;
        const double t=ms(target,(it-1)->at)/ms(it->at,(it-1)->at);
        auto out=current;
        out.position.x=mix(previous.position.x,current.position.x,t);
        out.position.y=mix(previous.position.y,current.position.y,t);
        out.position.z=mix(previous.position.z,current.position.z,t);
        out.heading=previous.heading+t*wrap_angle(current.heading-previous.heading);
        out.side={-std::sin(out.heading),0,std::cos(out.heading)};
        out.speed=mix(previous.speed,current.speed,t);
        out.progress=mix(previous.progress,current.progress,t);
        out.travel=mix(previous.travel,current.travel,t);
        out.steering=mix(previous.steering,current.steering,t);
        out.motion=mix_motion(previous.motion,current.motion,t);
        return out;
    }
};

int limit_ms(const CustomRoute& route) {
    if (route.route_code.find(".n.")==string::npos) return 20*60000;
    const auto metres=clamp(std::round(route.length_m*1000)/1000,0,60000);
    return std::max(60,int(std::ceil(metres*60/18000)))*60000;
}

} // namespace

struct FriendsRoom::Impl {
    std::shared_ptr<FriendsTransport> transport_;
    std::shared_ptr<FriendsClock> clock_;
    std::unique_ptr<FriendsListener> listener;
    std::vector<std::unique_ptr<Link>> links,closing;
    std::vector<string> addresses{"127.0.0.1"};
    enum class Panel { Lobby, Create, Invite, Leave };
    Panel panel=Panel::Lobby;
    std::optional<Endpoint> preview;
    int address=0, me=-1, accepted_version=0;
    Endpoint endpoint;
    State room;
    string notice;
    Maps maps;
    string destination,revision;
    bool loading=false;
    const MapLibrary* library=nullptr;
    LocalEntry package,pending;
    string layout;
    std::future<LocalEntry> compiling,abandoned;
    std::optional<MapDownload> download;
    bool receiving=false;
    bool waiting() const {
        return std::any_of(links.begin(),links.end(),[](auto& link){return link->waiting_map;});
    }
    LocalEntry lookup(const string& id,const string& rev) const {
        if(library) for(auto& m:library->maps()) if(m->desc.id==id+"@"+rev) return m;
        return {};
    }
    static bool shareable(const LocalEntry& m) {
        return m && !m->temporary && !m->canonical.empty() && m->canonical.size()<=map_limits::transfer_bytes && !m->courses.empty();
    }
    void arrived(Link& peer,bool cached=false) {
        peer.queue(string(cached?"HAVE2 ":"ARRIVED ")+package->desc.id.substr(0,package->desc.id.find('@'))+" "+
                   package->revision+" "+package->hash);
    }
    bool begin_package(Link& peer,std::istringstream& in,Time current) {
        string id,rev,hash;
        size_t bytes;
        if(!library || peer.seat<0 || !destination.empty() || receiving || compiling.valid() ||
           (room.phase!=Lobby && !reconnecting()) || !(in>>id>>rev>>hash>>bytes) || !end(in) ||
           id.size()>48 || rev.size()>64 || hash.size()!=64 ||
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=string::npos ||
           rev.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._")!=string::npos ||
           hash.find_first_not_of("0123456789abcdef")!=string::npos ||
           !bytes || bytes>map_limits::transfer_bytes) {
            notice="房间地图信息无效或超过传输上限";
            return false;
        }
        // A brief reconnect keeps the previously validated room package.
        // Re-downloading it could consume the whole seat reservation.
        if(reconnecting() && package && package->desc.id==id+"@"+rev &&
           package->canonical.size()==bytes && package->hash==hash) {
            arrived(peer,true);
            return true;
        }
        download.emplace(MapDownload{id,rev,hash,{},bytes,current});
        receiving=dirty=true;
        peer.queue("NEXT2 0");
        return true;
    }
    bool receive_piece(Link& peer,std::istringstream& in,const BudgetContext& ctx,Time current) {
        size_t offset;
        string piece;
        if(!download || !(in>>offset) || offset!=download->text.size() || in.get()!=' ' ||
           !std::getline(in,piece) || piece.size()!=std::min(map_chunk,download->bytes-offset)) {
            notice="房间地图分块不完整，请重新加入";
            return false;
        }
        download->text+=piece;
        download->progress=current;
        dirty=true;
        if(download->text.size()<download->bytes) {
            peer.queue("NEXT2 "+to_string(download->text.size()));
            return true;
        }
        auto incoming=std::move(*download);
        download.reset();
        receiving=false;
        auto& id=incoming.id;
        auto& rev=incoming.revision;
        auto& hash=incoming.hash;
        auto& text=incoming.text;
        auto key=id+"@"+rev;
        auto local=lookup(id,rev);
        if(package && package->desc.id==key) local=package;
        const bool current_map=ctx.world.campus()==id && ctx.world.map_revision()==rev;
        if(local && current_map) {
            // The active scene already resolved its library entry on load.
            try { local=resolve_local_map(local); }
            catch(const std::exception&) {notice="本机地图读取失败，请检查原稿";return false;}
        }
        if(local) {
            if(local->hash!=hash || (!local->deferred && local->canonical!=text)) {
                notice="同修订地图内容不同，请房主另存新修订";
                return false;
            }
            if(current_map) {
                package=local;
                arrived(peer);
                return true;
            }
        }
        if(room.phase!=Lobby) return false;
        dirty=true;
        if(local && !local->deferred) {
            destination=key;
            pending=local;
        } else {
            // Keep the game and TCP heartbeat running even on slow phones.
            try {
                compiling=std::async(std::launch::async,[copy=*library,local,key,hash,text=std::move(text)]() mutable {
                    auto map=local?resolve_local_map(local):copy.receive(std::move(text));
                    if(local && map->canonical!=text) throw std::runtime_error("同修订地图内容不同");
                    if(map->desc.id!=key || map->hash!=hash || map->courses.empty())
                        throw std::runtime_error("房间地图内容不一致");
                    return map;
                });
                receiving=true;
            } catch(const std::exception&) {
                notice="无法开始校验房间地图";
                return false;
            }
        }
        return true;
    }
    std::array<string,capacity> tickets{};
    std::array<Time,capacity> expires{};
    Time retry_until{},next_retry{};
    CruiseFrame flow;
    std::optional<CruiseFrame> pending_flow;
    Time flow_sent{};
    void clear_flow() {
        flow={};
        pending_flow.reset();
        flow_sent={};
    }
    int pending_result=0;
    string pending_wire;
    std::optional<SpeedResult> local_speed,award;
    int credited_version=0;
    // Only the previous confirmed round can be missed by a returning seat.
    // Keep its original map/rules until the next race or ticket release.
    std::array<string,capacity> resume_states{};

    Impl(std::shared_ptr<FriendsTransport> transport, std::shared_ptr<FriendsClock> clock)
        : transport_(std::move(transport)), clock_(std::move(clock)) {}

    Time now() const { return clock_->now(); }
    bool reconnecting() const { return retry_until!=Time{}; }
    void close_room(const string& why) {
        const auto t=now();
        for (auto& peer:links) if (peer->seat>=0) {
            peer->queue(host()?"CLOSE":"LEAVE");
            peer->last=t;
            if(!peer->drain(t) && closing.size()<8) closing.push_back(std::move(peer));
        }
        fail(why);
    }
    bool accepts_map(const MapWorldQuery& world) const {
        if(!loading) return true;
        if(pending) return world.preview() && pending->desc.id==world.campus()+"@"+world.map_revision();
        return !world.preview() && destination==world.campus() && (revision.empty() || revision==world.map_revision());
    }
    void request_map(Link& peer) {
        peer.waiting_map=true;
        peer.sent_map=0;
        peer.map_progress=now();
        if(package) {
            if(peer.pack2) peer.queue("PACK2 "+route.campus+" "+route.map_revision+" "+package->hash+" "+
                                     to_string(package->canonical.size()));
        }
        else peer.queue("MAP "+route.campus+" "+route.map_revision);
    }
    void loaded(const BudgetContext& ctx) {
        if (!loading) return;
        bool success=accepts_map(ctx.world);
        loading=false;
        destination.clear();
        revision.clear();
        dirty=true;
        if (!success) {
            pending.reset();
            if (host()) notice="换图失败，已保留原赛道";
            else close_room("无法加载房主的地图，请确认地图版本一致");
            return;
        }
        package=std::exchange(pending,{});
        clear_flow();
        tracks={};
        poses.clear();
        radar.clear();
        if (host()) {
            if (ctx.courses.empty() || !set_course(ctx,ctx.courses.front().route.route_code)) {
                close_room("目标地图缺少可用赛道");
                return;
            }
            if (room.format==Blind) draw_route(ctx);
            room.reset_ready();
            for (auto& peer:links) if (peer->seat>=0) request_map(*peer);
            publish();
        } else {
            route={};
            if (package && !links.empty()) arrived(*links.front());
            else if (!links.empty()) links.front()->queue("ARRIVED "+ctx.world.campus()+" "+ctx.world.map_revision());
        }
    }
    CustomRoute route;
    std::optional<FriendsLaunch> launch;
    BikeParts parts;
    DrivingTuning setup;
    std::array<Player,capacity> raced;
    Time sky_origin{};
    bool unchanged(const BudgetContext& ctx) const { return ctx.parts==parts && ctx.tuning==setup; }
    VehicleId local_vehicle=VehicleId::Bike;
    Time go{},sent{},heartbeat{};
    bool dirty=false, broadcast=false, reported=false;
    std::array<Track,capacity> tracks{};
    std::uint64_t next_display_track=0;
    std::vector<RivalPose> poses,district_replay;
    std::vector<Vec3> radar;
    SkinPtr skin;
    std::array<SkinPtr,capacity> skins{};
    std::array<std::array<string,capacity>,capacity> sent_skins{};
    std::vector<std::pair<int,Vec3>> impulses;
    std::array<std::optional<Vec3>,capacity> pings{};
    int last_ping=-4000, clock_label=-1;
    ChaseLock lock;
    Time deadline{};
    int elapsed(Time current) const { return int(ms(current,go)); }
    bool chasing() const { return room.phase==Race && room.tag(); }
    const DistrictScene* scene() const { return district_scene(route.campus,route.map_revision); }
    string district_result() const {
        const auto& d=room.district;
        if (d.winner<0 || d.runner<0 || room.hunter<0) return {};
        if (room.players[room.hunter].result<0 || room.players[d.runner].result<0) return name(d.winner)+" 对手退赛";
        if (d.exit>=0) return name(d.winner)+" 从 "+scene()->zones[d.exit].name+" 撤离";
        return name(d.winner)+(room.players[d.runner].result>=district_limit?" 守住出口":" 抓获跑者");
    }
    bool locked() const {
        return chasing() && (reported || room.players[me].result ||
            (room.hunter==me && elapsed(now())<room.lead()));
    }
    void draw_route(const BudgetContext& ctx) {
        std::vector<const OfficialCourse*> choices;
        for (auto& c:ctx.courses) if (c.awards_medals() && c.route.official) choices.push_back(&c);
        if (!choices.empty()) set_course(ctx,choices[std::uniform_int_distribution<size_t>(
            0,choices.size()-1)(random)]->route.route_code);
    }
    std::mt19937 random{std::random_device{}()};

    bool host() const { return listener!=nullptr; }
    bool active() const { return host() || reconnecting() || !links.empty(); }
    void publish() { dirty=broadcast=true; }
    void fail(string why) {
        panel=Panel::Lobby;
        preview.reset();
        listener.reset();
        // Destroying a live async future would block the UI. Retain at most
        // one cancelled job beside the current one, and ignore its result.
        if(compiling.valid() && !abandoned.valid()) abandoned=std::move(compiling);
        package.reset(); pending.reset(); download.reset(); receiving=false;
        links.clear();
        clear_flow();
        room={};
        destination.clear(); revision.clear(); maps.clear(); loading=false;
        tickets={}; expires={}; retry_until={}; pending_result=0; route={};
        // A CLOSE can follow the final STATE in the same receive buffer.
        // The already confirmed award belongs to the caller until taken.
        pending_wire.clear(); local_speed.reset(); credited_version=0;
        resume_states={};
        poses.clear();
        radar.clear(); impulses.clear(); skins={}; sent_skins={};
        tracks={};
        me=-1;
        accepted_version=0;
        launch.reset();
        dirty=true;
        broadcast=false;
        notice=std::move(why);
    }
    bool set_course(const BudgetContext& ctx,const string& code) {
        if(ctx.world.preview() && (!package || std::none_of(package->courses.begin(),package->courses.end(),
            [&](auto& c){return c.route.route_code==code;}))) return false;
        string geometry;
        auto built=resolve_career_route(code,ctx.world,ctx.courses,&geometry);
        if (!built || built->gates.size()<2 || route_variant_code(*built)!=code) return false;
        built->route_code=code;
        if (!built->official && ctx.selected && route_variant_code(*ctx.selected)==code && !ctx.selected->name.empty())
            built->name=ctx.selected->name;
        layout=std::move(geometry);
        route=std::move(*built);
        return true;
    }
    bool eligible(const BudgetContext& ctx) const {
        return ctx.vehicle==room.vehicle && room.accepts(ctx.parts,ctx.tuning);
    }
    void open(const BudgetContext& ctx) {
        if(ctx.world.preview()) {
            package=lookup(ctx.world.campus(),ctx.world.map_revision());
            // Hosting starts from the already loaded map, so this is a cache hit.
            try { if(package) package=resolve_local_map(package); }
            catch(const std::exception&) {fail("本机地图读取失败，请检查原稿");return;}
            if(!shareable(package)) {
                fail("需要已安装、有赛道且规范化后不超过 "+to_string(map_limits::transfer_bytes)+" 字节的地图");
                return;
            }
        }
        if ((!ctx.selected || !set_course(ctx,route_variant_code(*ctx.selected))) &&
            (ctx.courses.empty() || !set_course(ctx,ctx.courses.front().route.route_code))) {
            fail("本地图缺少可用赛道");
            return;
        }
        std::uint16_t bound_port=0;
        if (!endpoint.set(addresses[address],0) ||
            !(listener=transport_->listen(endpoint.ip,endpoint.port,bound_port)) ||
            bound_port==0) {
            fail("无法创建房间，请检查所选地址");
            return;
        }
        endpoint.port=bound_port;
        endpoint.speed=false;
        endpoint.code=room_code();
        me=0;
        room.players[me].here=true;
        room.traffic=ctx.traffic;
        room.sky=ctx.sky;
        room.sky.wind_clock=0;
        if(ctx.rain && room.sky.mode==SkyMode::Clear) room.sky.mode=SkyMode::Showers;
        sky_origin=now();
        room.vehicle=ctx.vehicle;
        publish();
    }
    std::optional<Endpoint> parse_invite(string message) {
        if(message.empty()) { notice="剪贴板为空，请先复制完整邀请"; return {}; }
        if (message.starts_with("FZ2-") && !message.starts_with("FZ2-C4 ") && !message.starts_with("FZ2-4 ")) {
            notice="联机协议版本不支持，请与房主更新到同一版本";
            return {};
        }
        Endpoint target;
        if (!target.parse(std::move(message))) {
            notice="请先复制房主发来的完整二代邀请";
            return {};
        }
        return target;
    }
    void join(const BudgetContext& ctx,string message) {
        auto target=parse_invite(std::move(message));
        if(!target) return;
        endpoint=std::move(*target);
        if (!dial(ctx)) fail("连接失败，请检查地址和房间码");
    }
    bool dial(const BudgetContext& ctx) {
        auto conn=transport_->dial(endpoint.ip,endpoint.port);
        if (!conn) return false;
        auto peer=std::make_unique<Link>(std::move(conn),true,now());
        peer->queue((endpoint.speed?"HELLO-C4 ":"HELLO7 ")+endpoint.code+" "+ctx.world.campus()+" "+ctx.world.map_revision()+" "+
            (me<0?"-":tickets[me]));
        // Version zero is outside race versions. PACK2 requires a map library.
        if(library) peer->queue("CAPS 0 PACK2");
        links.push_back(std::move(peer));
        return true;
    }
    void accept_one() {
        if (!listener || links.size()>=8) return;
        auto conn=listener->accept();
        if (!conn) return;
        links.push_back(std::make_unique<Link>(std::move(conn),false,now()));
    }
    string state_payload(Time current) const {
        std::ostringstream out;
        out<<" "<<room.version<<" "<<room.phase<<" "<<room.format<<" "<<room.round<<" "
           <<room.traffic;
        write_sky(out,room.sky);
        out<<" "<<std::max(0.,ms(current,sky_origin))<<" "<<int(room.budget)<<" "<<int(room.vehicle)<<" "<<room.mode
           <<" "<<room.collision<<" "<<room.illegal<<" "<<room.random_budget<<" "<<room.tuning<<" "<<room.cap<<" "<<room.hunter<<" "<<room.minimum<<" "<<room.maximum<<" "<<room.custom
           <<" "<<int(room.phase==Tuning?clamp(ms(deadline,current),0,180000):clamp(ms(go,current),0,5000))<<" "<<route.route_code;
        if(package) out<<" "<<package->hash<<" "<<layout;
        if(endpoint.speed) out<<" "<<SpeedResult::version<<" "<<speed_target(room.vehicle);
        if (room.format==District) {
            auto& d=room.district;
            out<<" "<<d.runner<<" "<<d.trigger<<" "<<d.at<<" "<<d.exit<<" "<<d.winner;
        }
        for (auto& p:room.players) {
            out<<" "<<p.here<<" "<<p.ready<<" "<<p.result<<" "<<p.wins<<" "<<p.points<<" "<<p.finishes<<" "<<p.total<<" "<<p.stock<<" "<<p.cloak_start<<" "<<p.offline;
            if (p.ready) write_build(out,p.parts,p.tuning);
            if (endpoint.speed) out<<" "<<int(p.speed)<<" "<<std::setprecision(17)<<p.speed_time;
        }
        return out.str();
    }
    void snapshot(Time current) {
        const auto data=state_payload(current);
        for (auto& link:links) if (link->seat>=0 && !link->waiting_map) {
            link->queue("STATE "+to_string(link->seat)+data);
            // Warm peer caches during setup so large models do not delay countdown.
            if (room.phase!=Race) send_skins(*link);
        }
        broadcast=false;
    }

    void kickoff(const BudgetContext& ctx,int delay) {
        clear_flow();
        resume_states={};
        raced=room.players;
        const auto budget=room.random_budget || room.custom>=0 ? BudgetClass::Open : room.budget;
        parts=raced[me].parts;
        setup=raced[me].tuning;
        radar.clear(); impulses.clear(); pings={}; lock={}; last_ping=-4000;
        // Keep the clock, gates and route identity identical. Stagger only the
        // start positions across the first gate if the road has enough space.
        auto grid=route;
        const auto& gate=grid.gates.front();
        int index=0;
        for (int i=0;i<me;++i) index+=room.players[i].here;
        const double lane=(index-(room.count()-1)*.5)*1.45;
        const auto x=grid.start_pos.x+gate.side.x*lane,z=grid.start_pos.z+gate.side.z*lane;
        if (room.format==District) {
            auto& d=*scene();
            grid.start_pos={d.x,ctx.world.ride_elevation(d.x,d.z)+.041,d.z};
            grid.start_heading=d.heading;
        } else if (std::abs(lane)+.7<=gate.half_width && ctx.world.safe_to_ride(x,z,false,false)) {
            grid.start_pos.y+=ctx.world.ride_elevation(x,z)-ctx.world.ride_elevation(grid.start_pos.x,grid.start_pos.z);
            grid.start_pos.x=x;
            grid.start_pos.z=z;
        }
        launch=FriendsLaunch{{std::move(grid),room.vehicle,parts,room.sky.at_start().sample().wet>=.32f,room.traffic,budget,setup},
            std::max(1,int(std::round(delay*.12))),room.mode?std::optional{RideMode(room.mode-1)}:std::nullopt};
        reported=false;
        pending_result=0;
        pending_wire.clear();
        local_speed.reset();
        tracks={};
        poses.clear();
        dirty=true;
    }
    void confirm_speed() {
        // The terminal version is the race version plus the ready reset.
        if (!endpoint.speed || me<0 || room.phase!=Done || room.round!=1 ||
            credited_version==room.version || !local_speed) return;
        const auto& local=room.players[me];
        if (local.speed==SpeedVerdict::Passed && local_speed->verdict==local.speed &&
            local_speed->attempt+1==std::uint64_t(room.version) && local.result>0 &&
            local_speed->section==speed_section(route,room.vehicle) &&
            std::abs(local.speed_time-local_speed->metrics.elapsed_ms)<.001) {
            award=local_speed;
            credited_version=room.version;
        }
    }
    bool receive_state(Link& link,std::istringstream& in,const BudgetContext& ctx,Time current) {
        State next;
        int id,budget,vehicle,delay;
        string code;
        double elapsed_sky;
        if (!(in>>id>>next.version>>next.phase>>next.format>>next.round>>next.traffic)) return false;
        // A second reconnect can repeat an already consumed Done + Lobby
        // pair, possibly after a map change. Never roll back to those states.
        if (endpoint.speed && reconnecting() && id==me && id==link.seat && credited_version &&
            room.phase==Lobby && next.version<room.version &&
            ((next.phase==Done && next.version==credited_version) ||
             (next.phase==Lobby && next.version==credited_version+1))) return true;
        if (!read_sky(in,next.sky) || !(in>>elapsed_sky) || !(elapsed_sky>=0 && elapsed_sky<=1e12) ||
            !(in>>budget>>vehicle>>next.mode>>next.collision>>next.illegal>>next.random_budget>>next.tuning
                >>next.cap>>next.hunter>>next.minimum>>next.maximum>>next.custom>>delay>>code) || next.mode<0 || next.mode>3 ||
            id<1 || id>=capacity || (me>=0 && me!=id) || next.version<room.version || next.version>1000000000 ||
            next.phase<Lobby || next.phase>Tuning || next.format<Single || next.format>District ||
            next.hunter<-1 || next.hunter>=capacity || (next.tag() && next.phase==Race && next.hunter<0) ||
            next.tuning<0 || next.tuning>180 || next.cap<0 || !next.valid_limits() ||
            next.round<0 || next.round>rounds[next.format] || next.traffic<0 || next.traffic>3 ||
            budget<0 || budget>int(BudgetClass::Open) || vehicle<0 || vehicle>1 || delay<0 || delay>(next.phase==Tuning?180000:5000)) return false;
        string geometry;
        if(ctx.world.preview()) {
            string hash;
            if(!package || package->desc.id!=ctx.world.campus()+"@"+ctx.world.map_revision() ||
               !(in>>hash>>geometry) || hash!=package->hash) return false;
        }
        next.budget=BudgetClass(budget);
        next.vehicle=VehicleId(vehicle);
        if (endpoint.speed) {
            unsigned rules;
            int target;
            if (next.format!=Single || !(in>>rules>>target) || rules!=SpeedResult::version ||
                target!=speed_target(next.vehicle)) {
                notice="保速挑战规则版本不一致";
                return false;
            }
        }
        if (next.format==District) {
            auto& d=next.district;
            const auto* s=district_scene(ctx.world.campus(),ctx.world.map_revision());
            auto course=s?find_official_course(ctx.courses,s->course,false,1):nullptr;
            if (!course || code!=course->route.route_code || next.vehicle!=VehicleId::Bike ||
                next.traffic || next.collision || next.tuning || next.random_budget || next.illegal ||
                next.limit()>=0 || next.phase==Tuning ||
                !(in>>d.runner>>d.trigger>>d.at>>d.exit>>d.winner) ||
                d.runner<-1 || d.runner>=capacity || d.trigger<-1 || d.trigger>1 ||
                d.at<0 || d.at>=district_limit || (d.exit!=-1 && d.exit!=2 && d.exit!=3) ||
                d.winner<-1 || d.winner>=capacity ||
                (next.phase!=Lobby && (d.runner<0 || next.hunter<0 || d.runner==next.hunter))) return false;
        }
        for (auto& p:next.players) {
            if (!(in>>p.here>>p.ready>>p.result>>p.wins>>p.points>>p.finishes>>p.total>>p.stock>>p.cloak_start>>p.offline) ||
                p.cloak_start< -1 || p.cloak_start>duration_ms ||
                p.result<-1 || p.result>12120000 || p.wins<0 || p.points<0 || p.finishes<0 || p.total<0) return false;
            if (p.ready && (!p.here || !read_build(in,next,p.parts,p.tuning))) return false;
            if (endpoint.speed) {
                int verdict;
                if (!(in>>verdict>>p.speed_time) || verdict<0 || verdict>int(SpeedVerdict::Incomplete) ||
                    !(p.speed_time>=0 && p.speed_time<=std::max(0,p.result)+1) ||
                    ((p.result<=0)!=(verdict==int(SpeedVerdict::Pending))) ||
                    (verdict==int(SpeedVerdict::Passed) && p.speed_time<=0)) return false;
                p.speed=SpeedVerdict(verdict);
            }
        }
        if (!end(in) || !next.players[id].here || !next.players[0].here || tickets[id].empty()) return false;
        if (endpoint.speed && next.phase==Done && next.round &&
            ((room.phase!=Race && room.phase!=Done) || next.version!=room.version+int(room.phase==Race) ||
             next.vehicle!=room.vehicle || next.round!=room.round || code!=route.route_code)) return false;
        if (next.format==District && next.count()>2) return false;
        if (me<0 && next.phase!=Lobby) return false;
        const bool starting=next.phase==Race && room.phase!=Race;
        const bool tuning=next.phase==Tuning && room.phase!=Tuning;
        if (starting || tuning) {
            if (me<0 || next.version!=room.version+1 || next.round!=room.round+int(starting) ||
                next.vehicle!=room.vehicle || next.budget!=room.budget || next.traffic!=room.traffic ||
                next.sky!=room.sky || next.format!=room.format || next.mode!=room.mode ||
                next.collision!=room.collision || next.illegal!=room.illegal || next.tuning!=room.tuning ||
                next.minimum!=room.minimum || next.maximum!=room.maximum || next.custom!=room.custom ||
                next.random_budget!=room.random_budget || code!=route.route_code || ctx.vehicle!=room.vehicle ||
                tuning!=room.before_tuning()) return false;
            if (room.phase!=Tuning && ((!room.startable() && !reconnecting()) || accepted_version!=room.version)) return false;
            if (starting) {
                const auto& racer=next.players[id];
                if (!racer.ready || next.cap!=room.cap) return false;
                if (racer.stock) {
                    if (room.phase!=Tuning || racer.parts!=BikeParts{} || racer.tuning!=DrivingTuning{}) return false;
                } else if (accepted_version!=room.version || !eligible(ctx) || !unchanged(ctx) || racer.parts!=parts || racer.tuning!=setup) return false;
            }
            if (tuning) deadline=current+std::chrono::milliseconds(delay);
        }
        if (me<0 || code!=route.route_code) {
            if ((next.phase!=Lobby && !(next.phase==Between && next.format==Blind)) || !set_course(ctx,code)) return false;
        }
        if(ctx.world.preview() && geometry!=layout) {
            notice="房间计时门布局不同，请检查游戏版本";
            return false;
        }
        if (room.phase==Race && next.phase==Race && (next.version!=room.version || code!=route.route_code ||
            next.vehicle!=room.vehicle || next.format!=room.format || next.round!=room.round ||
            next.hunter!=room.hunter || next.sky!=room.sky || next.players[id].parts!=parts || next.players[id].tuning!=setup)) return false;
        if ((room.phase==Race)!=(next.phase==Race)) tracks={};
        for(int i=0;i<capacity;++i)
            if (!next.players[i].here || next.players[i].offline) tracks[i]={};
        sky_origin=current-std::chrono::milliseconds(std::int64_t(elapsed_sky));
        room=next;
        me=link.seat=id;
        // One TCP read can contain both the finish and a rematch.
        confirm_speed();
        if (reconnecting()) {
            retry_until={};
            if (room.phase==Race && !starting && pending_result && !room.players[id].result)
                link.queue(pending_wire);
            if (room.phase!=Race && room.phase!=Done && accepted_version==room.version && !room.players[id].ready
                && eligible(ctx) && unchanged(ctx)) ready(ctx,true);
        }
        dirty=true;
        notice.clear();
        if (starting) {
            go=current+std::chrono::milliseconds(delay);
            kickoff(ctx,delay);
        }
        return true;
    }
    void ready(const BudgetContext& ctx,bool enable) {
        accepted_version=enable?room.version:0;
        if (enable) {
            parts=ctx.parts;
            setup=ctx.tuning;
            skins[me]=skin;
            if (!host()) send_skin(*links.front(),me);
        }
        if (host()) {
            room.players[me].ready=enable;
            room.players[me].parts=parts;
            room.players[me].tuning=setup;
            publish();
        } else {
            std::ostringstream out;
            out<<"READY "<<room.version<<" "<<enable;
            if (enable) write_build(out,parts,setup);
            links.front()->queue(out.str());
        }
    }
    void send_skin(Link& link,int id) {
        auto& cached=sent_skins[host()?link.seat:0][id];
        const string hash=skins[id]?skins[id]->hash:"";
        if (hash==cached) return;
        cached=hash;
        link.queue("SKIN "+to_string(id)+" "+(skins[id]?skins[id]->json:"-"));
    }
    void send_skins(Link& link) {
        for (int i=0;i<capacity;++i)
            if (room.players[i].here && i!=link.seat) send_skin(link,i);
    }
    void start(const BudgetContext& ctx, Time current) {
        room.begin_round();
        for (auto& peer:links) if (peer->seat>=0) send_skins(*peer);
        go=current+5s;
        kickoff(ctx,5000);
        publish();
    }
    // C1 rooms send measurements, never a client-issued pass. The host checks
    // this round's ordered splits, elapsed time and distance before applying
    // the exact same threshold as a solo attempt. This is a trusted LAN game,
    // not an authoritative replay of remote input.
    string speed_report(const TimeTrialSession& trial) {
        const auto* s=trial.speed_result();
        if (!s || !trial.last_record() || s->attempt!=std::uint64_t(room.version) ||
            s->section!=speed_section(route,room.vehicle) || s->rules!=SpeedResult::version ||
            s->verdict==SpeedVerdict::Interrupted || s->verdict==SpeedVerdict::Incomplete) return " 0";
        local_speed=*s;
        const auto& m=s->metrics;
        std::ostringstream out;
        out<<std::setprecision(17)<<" "<<s->rules<<" "<<s->attempt<<" "<<m.gates<<" "<<m.elapsed_ms
           <<" "<<m.distance<<" "<<m.min_speed<<" "<<m.max_speed;
        for (double split:trial.last_record()->splits_ms) out<<" "<<std::llround(split*1000);
        return out.str();
    }
    bool settle_speed(Player& p,std::istringstream& in,int duration,Time current) {
        SpeedResult s;
        if (!(in>>s.rules)) return false;
        if (s.rules==0 && end(in)) {
            p.speed=SpeedVerdict::Interrupted;
            return true;
        }
        auto& m=s.metrics;
        if (s.rules!=SpeedResult::version ||
            !(in>>s.attempt>>m.gates>>m.elapsed_ms>>m.distance>>m.min_speed>>m.max_speed) ||
            s.attempt!=std::uint64_t(room.version) || m.gates!=int(route.gates.size()) ||
            !(m.min_speed>=-1000 && m.max_speed<=1000 && m.max_speed>=m.min_speed &&
              m.elapsed_ms>0 && m.distance>0 && m.distance<=m.elapsed_ms*1.5)) return false;
        double first=0,last=0,lower_bound=0;
        for (int i=0;i<m.gates;++i) {
            std::int64_t us;
            if (!(in>>us) || us<0 || us>std::int64_t(duration+1)*1000) return false;
            const double at=us*.001;
            if (i==0) first=at;
            else {
                if (at<=last) return false;
                const auto& a=route.gates[i-1];
                const auto& b=route.gates[i];
                const double d=std::hypot(a.pos.x-b.pos.x,a.pos.z-b.pos.z);
                lower_bound+=std::max(0.,d-a.half_width-b.half_width-3.2);
            }
            last=at;
        }
        if (!end(in) || std::abs(last-duration)>.501 || std::abs(last-first-m.elapsed_ms)>.002 ||
            m.distance+1<lower_bound || duration>ms(current,go)+1000) return false;
        s.section=speed_section(route,room.vehicle);
        const auto verdict=judge_speed(s,route,room.vehicle,room.version);
        if (verdict==SpeedVerdict::Incomplete) return false;
        p.speed=verdict;
        p.speed_time=m.elapsed_ms;
        return true;
    }
    void finish(int result,const TimeTrialSession* trial=nullptr) {
        if (reported || room.phase!=Race || room.players[me].result) return;
        reported=true;
        const string report=endpoint.speed && result>0 && trial?speed_report(*trial):string{};
        if (host()) {
            auto& p=room.players[me];
            if (!report.empty()) {
                std::istringstream in(report);
                if (!settle_speed(p,in,result,now())) p.speed=SpeedVerdict::Incomplete;
            }
            p.result=result;
            publish();
        }
        else {
            pending_result=result;
            pending_wire=(endpoint.speed?"RESULT-C1 ":"RESULT ")+to_string(room.version)+" "+to_string(result)+report;
            if (!reconnecting()) links.front()->queue(pending_wire);
        }
    }

    void cloak(int id,Time current) {
        int t=elapsed(current);
        auto& p=room.players[id];
        if (!chasing() || room.format==District || id==room.hunter || p.result || t<0 || t>=duration_ms ||
            (p.cloak_start>=0 && t-p.cloak_start<cooldown_ms)) return;
        p.cloak_start=t;
        publish();
    }
    // The TCP relay binds each impulse to its sender and to the current round.
    // Timestamps use the shared start clock, independent of device wall time.
    void contact(int from,int to,double at,double x,double z,Time current) {
        if (from<0 || from>=capacity || to<0 || to>=capacity || from==to ||
            !room.collision || room.phase!=Race || !room.players[from].here || !room.players[to].here ||
            room.players[from].result || room.players[to].result || at<0 ||
            !(std::abs(elapsed(current)-at)<=650 && std::hypot(x,z)<=6+8*std::numeric_limits<double>::epsilon()) ||
            (!x && !z)) return;
        if (to==me) {
            if (impulses.size()<capacity) impulses.emplace_back(from,Vec3{x,0,z});
        } else {
            std::ostringstream out;
            out<<std::setprecision(17)<<"HIT "<<room.version<<" "<<from<<" "<<to<<" "<<at<<" "<<x<<" "<<z;
            for (auto& peer:links) if (peer->seat==to || !host()) peer->queue(out.str());
        }
    }
    bool command(Link& peer,std::istringstream& in,const string& op,Time current) {
        if (peer.seat<0) {
            string key,map,rev,ticket;
            auto reject=[&](const string& reason) {
                peer.queue(reason);
                peer.flush();
                return false;
            };
            if (op!=(endpoint.speed?"HELLO-C4":"HELLO7")) return reject("RULES");
            if (!(in>>key>>map>>rev>>ticket) || !end(in) || key!=endpoint.code) return false;
            // An in-flight host swap has no stable map to advertise until loaded().
            if(receiving || !destination.empty()) return ticket=="-" ? reject("SWAPPING") : false; // Retry a known seat after the swap.
            if (ticket=="-") {
                if (room.phase!=Lobby) return reject("BUSY");
                if (room.count()==(room.format==District?2:capacity)) return reject(room.format==District?"DUEL":"FULL");
                for (int i=1;i<capacity;++i) if (!room.players[i].here) {
                    peer.seat=i;
                    tickets[i]=room_code()+room_code()+room_code()+room_code();
                    break;
                }
            } else {
                for (int i=1;i<capacity;++i) if (tickets[i]==ticket && room.players[i].here &&
                    (!room.players[i].offline || current<expires[i])) {
                    // A peer may reconnect before the old half-open socket times out.
                    for (auto& old:links) if (old->seat==i) { old->seat=-1; old->reset(); }
                    peer.seat=i;
                    break;
                }
                if (peer.seat<0) return reject("EXPIRED");
            }
            const int id=peer.seat;
            peer.resuming=ticket!="-";
            room.players[id].here=true;
            room.players[id].offline=false;
            expires[id]={};
            peer.queue("TICKET "+to_string(id)+" "+tickets[id]);
            if (endpoint.speed && room.phase==Lobby && ticket!="-" && !resume_states[id].empty())
                peer.queue(resume_states[id]);
            if (package || map!=route.campus || rev!=route.map_revision) request_map(peer);
            publish();
            return true;
        }
        if (op=="LEAVE" && end(in)) {
            disconnect(std::exchange(peer.seat,-1));
            return false;
        }
        if (op=="NEXT2") {
            size_t offset;
            if(!peer.waiting_map || !package || !(in>>offset) || !end(in) || offset!=peer.sent_map ||
               offset>=package->canonical.size()) return false;
            const size_t count=std::min(map_chunk,package->canonical.size()-offset);
            peer.queue("PART2 "+to_string(offset)+" "+package->canonical.substr(offset,count));
            peer.sent_map+=count;
            peer.map_progress=current;
            dirty=true;
            return true;
        }
        if (op=="ARRIVED" || op=="HAVE2") {
            string map,rev;
            string hash;
            if(op=="HAVE2" && (!package || peer.sent_map || !peer.resuming)) return false;
            if (!(in>>map>>rev) || !peer.waiting_map || map!=route.campus || rev!=route.map_revision ||
                (package && ((op=="ARRIVED" && peer.sent_map!=package->canonical.size()) ||
                             !(in>>hash) || hash!=package->hash)) || !end(in)) return false;
            peer.waiting_map=false;
            peer.resuming=false;
            publish();
            return true;
        }
        int version;
        if (!(in>>version)) return false;
        if (version!=room.version || peer.waiting_map) return true;
        auto& p=room.players[peer.seat];
        if (op=="CLOAK" && end(in)) { cloak(peer.seat,current); return true; }
        if (op=="READY" && (room.phase==Lobby || room.phase==Between || room.phase==Tuning)) {
            if (room.phase==Tuning && current>=deadline) return true;
            bool enable;
            if (!(in>>enable)) return false;
            if (enable && !read_build(in,room,p.parts,p.tuning)) return false;
            if (!end(in)) return false;
            if (room.phase==Lobby) resume_states[peer.seat].clear();
            p.ready=enable;
            publish();
            return true;
        }
        if (op==(endpoint.speed?"RESULT-C1":"RESULT") && room.phase==Race) {
            int duration;
            if (!(in>>duration)) return false;
            if (p.result) return true;
            if (duration!=-1 && (chasing() || duration<1 || duration>limit_ms(route)+120000 || current<go || ms(current,go)>=limit_ms(route))) return false;
            if (endpoint.speed && duration>0) {
                if (!settle_speed(p,in,duration,current)) return false;
            } else if (!end(in)) return false;
            p.result=duration;
            publish();
            return true;
        }
        return false;
    }

    bool receive(Link& peer,const string& line,const BudgetContext& ctx,Time current) {
        if(host() && peer.seat>=0 && !peer.pack2) {
            if(line=="CAPS 0 PACK2") {
                peer.pack2=true;
                if(peer.waiting_map && package) request_map(peer);
                return true;
            }
            if(peer.waiting_map && package && line!="LEAVE") {
                // RULES is also understood by clients predating PACK2.
                peer.queue("RULES");
                peer.flush();
                disconnect(std::exchange(peer.seat,-1));
                notice="访客地图协议不一致，请使用同版游戏";
                return false;
            }
        }
        if (line=="PING") return peer.seat>=0;
        std::istringstream in(line);
        string op;
        if (!(in>>op)) return false;
        if (op=="SKIN" && peer.seat>=0) {
            int id;
            if (!(in>>id) || id<0 || id>=capacity || id==me || (host() && id!=peer.seat) || in.get()!=' ') return false;
            if (room.phase==Race) return true;
            string json;
            if (!std::getline(in,json)) return false;
            try {
                if (json=="-") skins[id].reset();
                else if (!skins[id] || skins[id]->json!=json) skins[id]=parse_skin(json);
            } catch (const std::exception&) { skins[id].reset(); }
            if (host()) for (auto& other:links)
                if (other->seat>=0 && other->seat!=id && !other->waiting_map) send_skin(*other,id);
            return true;
        }
        if (op=="HIT" && peer.seat>=0) {
            int version,from,to;
            double at,x,z;
            if (line.size()>200 || !(in>>version>>from>>to>>at>>x>>z) || !end(in) ||
                (host()?from!=peer.seat:to!=me)) return false;
            if (version==room.version) contact(from,to,at,x,z,current);
            return true;
        }
        if ((op=="POSE" || op=="RIDE") && peer.seat>=0) {
            int version,id;
            if (!(in>>version>>id) || id<0 || id>=capacity || id==me || (host() && id!=peer.seat)) return false;
            const bool cruising=op=="RIDE";
            if (peer.waiting_map || !destination.empty() || route.campus.empty() || version!=room.version ||
                cruising!=(room.phase!=Race) || !room.players[id].here || room.players[id].offline ||
                (!cruising && room.players[id].result)) return true;
            int vehicle=int(room.vehicle),impacts=0;
            if (cruising && (!(in>>vehicle>>impacts) || vehicle<0 || vehicle>1 || impacts<0)) return false;
            RivalPose p;
            auto& a=p.position;
            if (!(in>>a.x>>a.y>>a.z>>p.heading>>p.speed>>p.travel>>p.steering>>p.progress) || !read_motion(in,p.motion) ||
                !(std::abs(a.x)<100000 && std::abs(a.y)<100000 && std::abs(a.z)<100000 &&
                  std::abs(p.heading)<1e6 && std::abs(p.speed)<1000 && std::abs(p.travel)<1e7 &&
                  std::abs(p.steering)<100 && p.progress>=0 && p.progress<=route.gates.size())) return false;
            p.vehicle=VehicleId(vehicle);
            p.seat=id;
            p.skin=skins[id];
            p.name=name(id);
            p.paint=paints[id];
            p.side={-std::sin(p.heading),0,std::cos(p.heading)};
            tracks[id].push(p,current,next_display_track);
            tracks[id].samples.back().impacts=impacts;
            if (host() && room.phase==Lobby) resume_states[id].clear();
            if (host()) for (auto& other:links)
                if (other->seat>=0 && other->seat!=id && !other->waiting_map) other->queue(line,true);
            return true;
        }
        if (host()) return command(peer,in,op,current);
        if (op=="FLOW") {
            int version;
            if (me<0 || peer.seat!=me || !(in>>version)) return false;
            if (version!=room.version || room.phase==Race || receiving || !destination.empty()) return true;
            CruiseFrame frame;
            if (!frame.read(in) || frame.density!=room.traffic) return false;
            pending_flow=std::move(frame);
            return true;
        }
        if (op=="TICKET") {
            int id;
            string ticket;
            if (peer.seat>=0 || !(in>>id>>ticket) || !end(in) || id<1 || id>=capacity ||
                ticket.size()!=32 || (me>=0 && (me!=id || tickets[id]!=ticket))) return false;
            tickets[id]=ticket;
            peer.seat=id;
            return true;
        }
        if (op=="PACK2") return begin_package(peer,in,current);
        if (op=="PART2") return receive_piece(peer,in,ctx,current);
        if (op.starts_with("PACK")) notice="房间地图协议不一致，请与房主更新到同一版本";
        if (op=="STATE") return !receiving && destination.empty() && receive_state(peer,in,ctx,current);
        if (op=="CLOSE") notice="房主已解散房间";
        if (op=="EXPIRED") notice="重连已超时，席位已释放";
        if (op=="DUEL") notice="街区捉人仅限两人";
        if (op=="FULL") notice="房间已有四人";
        if (op=="RULES") notice="联机协议或房间规则不一致，请与房主更新到同一版本";
        if (op=="SWAPPING") notice="房主正在换图，请稍后重新加入";
        if (op=="BUSY") notice="比赛已经开始，请等待房主重开";
        if (op=="MAP") {
            string map,rev;
            if (peer.seat<0 || receiving || !destination.empty() || room.phase!=Lobby ||
                !(in>>map>>rev) || !end(in) || !find_map_desc(build_map_catalog(),map) || map.size()>48 ||
                map.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=string::npos || rev.size()>64) return false;
            if (map==ctx.world.campus()) {
                notice="与房主的地图版本不一致";
                return false;
            }
            destination=map;
            revision=rev;
            dirty=true;
            return true;
        }
        return false;
    }
    void send_pose(const Rider& rider,int gate) {
        auto& p=rider.position;
        const auto m=ghost_motion(rider);
        std::ostringstream wire;
        wire<<std::setprecision(10)<<(room.phase==Race?"POSE ":"RIDE ")<<room.version<<" "<<me<<" ";
        if (room.phase!=Race) wire<<int(local_vehicle)<<" "<<rider.traffic.impacts<<" ";
        wire<<p.x<<" "<<p.y<<" "<<p.z<<" "
            <<rider.heading<<" "<<rider.speed<<" "<<rider.travel<<" "<<rider.steering<<" "<<gate
            <<" "<<m.lean<<" "<<m.pitch<<" "<<m.stand<<" "<<m.tuck<<" "<<m.pedal<<" "<<m.front<<" "<<m.rear<<" "<<m.foot;
        for (auto& other:links) if (other->seat>=0 && !other->waiting_map) other->queue(wire.str(),true);
    }
    void disconnect(int id) {
        if (id<0) return;
        auto& p=room.players[id];
        skins[id].reset();
        tickets[id].clear();
        resume_states[id].clear();
        expires[id]={};
        tracks[id]={};
        p.offline=false;
        sent_skins[id]={};
        if (room.phase==Lobby) p={};
        else {
            p.here=p.ready=false;
            if (!p.result) p.result=-1;
            if ((room.phase==Between || room.phase==Tuning) && room.count()<2) room.phase=Done;
        }
        notice=name(id)+" 已离开";
        publish();
    }
    void chase_step(MapWorldQuery& world,const Rider& rider,Time current) {
        const int t=elapsed(current);
        const int hunter=room.hunter;
        auto position=[&](int id)->std::optional<Vec3> {
            if (id==me) return rider.position;
            const auto& samples=tracks[id].samples;
            if (samples.empty() || ms(current,samples.back().at)>fresh_ms) return {};
            return samples.back().pose.position;
        };
        const bool district=room.format==District;
        if (district && t>=0 && t<district_limit) {
            auto& d=room.district;
            if (const auto runner=position(d.runner); runner && d.sample(*scene(),runner->x,runner->z,t))
                publish();
            if (d.exit>=0) return;
        }
        const auto origin=position(hunter);
        if (!origin || t<room.lead() || t>=room.duration() || room.players[hunter].result) return;
        int target=-1;
        double nearest=std::numeric_limits<double>::infinity();
        for (int i=0;i<capacity;++i) {
            const auto& p=room.players[i];
            if (i==hunter || !p.here || p.result) continue;
            if (const auto runner=position(i)) {
                double d=std::hypot(runner->x-origin->x,runner->z-origin->z);
                if (d<nearest && clear_sight(world,*origin,*runner,d,district?catch_distance:3.5)) { nearest=d; target=i; }
            }
        }
        if (lock.step(target,nearest,t)) {
            room.players[target].result=t;
            lock={};
            publish();
        }
    }
    // Browsing a room is also a free ride. The race's checkpoints, impulses,
    // visibility rules and results have no effect outside an active round.
    void cruise(const Rider& rider,Time current) {
        if (reconnecting()) return;
        if (skins[me]!=skin) {
            skins[me]=skin;
            if (host()) {
                for (auto& link:links)
                    if (link->seat>=0 && !link->waiting_map) send_skin(*link,me);
            } else send_skin(*links.front(),me);
        }
        if (room.count()>1 && ms(current,sent)>=pose_period) {
            sent=current;
            send_pose(rider,0);
        }
        for(int i=0;i<capacity;++i) {
            const auto& p=room.players[i];
            if(i==me || !p.here || p.offline || !tracks[i].visible(current)) continue;
            auto pose=tracks[i].sample(current);
            pose.pose_age_ms=ms(current,tracks[i].samples.back().at);
            radar.push_back(pose.position);
            poses.push_back(std::move(pose));
        }
    }
    void sample_peers(MapWorldQuery& world,const Rider& rider,Time current) {
        const int t=elapsed(current);
        if (room.format==District) {
            const auto& d=room.district;
            auto mark=[&](int index) {
                const auto& zone=scene()->zones[index];
                radar.push_back({zone.x,0,zone.z});
            };
            if (me==d.runner) {
                const int first=d.trigger<0?0:2;
                mark(first); mark(first+1);
            } else if (d.trigger>=0 && t-d.at<clue_ms) mark(d.trigger);
        }
        const bool ping=chasing() && t-last_ping>=4000;
        if (ping) { pings={}; last_ping=t; }
        for (int i=0;i<capacity;++i) {
            auto& p=room.players[i];
            if (i==me || !p.here || p.offline || p.result || !tracks[i].visible(current)) continue;
            auto pose=tracks[i].sample(current);
            pose.pose_age_ms=ms(current,tracks[i].samples.back().at);
            if (room.format==District) {
                // The hunter cannot see the runner during the lead. Keep the
                // same received samples for the post-round replay only.
                if (pose.pose_age_ms<=fresh_ms) district_replay.push_back(pose);
                const auto& a=rider.position;
                const auto& b=pose.position;
                if (t<0 || locked() || pose.pose_age_ms>fresh_ms ||
                    !clear_sight(world,a,b,std::hypot(a.x-b.x,a.z-b.z),reveal_distance)) continue;
            } else if (!chasing()) radar.push_back(pose.position);
            else {
                if (pose.pose_age_ms>fresh_ms) continue;
                const bool hunter=me==room.hunter;
                if (hunter || i==room.hunter) {
                    const double d=std::hypot(pose.position.x-rider.position.x,pose.position.z-rider.position.z);
                    const bool cloaked=p.cloak_start>=0 && t<p.cloak_start+cloak_ms;
                    if (ping && !cloaked) pings[i]=pose.position;
                    if (d<=(hunter?55:85)) radar.push_back(pose.position);
                    else {
                        if (!cloaked && pings[i]) radar.push_back(*pings[i]);
                        if (hunter || !room.players[me].result) continue;
                    }
                    if (!hunter) pose.name="捉人者";
                }
            }
            poses.push_back(std::move(pose));
        }
    }
    void update(const BudgetContext& ctx,const Rider& rider,const TimeTrialSession& trial) {
        if(!closing.empty()) {
            auto t=now();
            std::erase_if(closing,[&](auto& link){return link->drain(t);});
        }
        if(abandoned.valid() && abandoned.wait_for(0ms)==std::future_status::ready) abandoned={};
        if(compiling.valid() && compiling.wait_for(0ms)==std::future_status::ready) {
            try {
                auto result=compiling.get();
                if(receiving) {
                    pending=std::move(result);
                    destination=pending->desc.id;
                    receiving=false;
                    dirty=true;
                }
            } catch(const std::exception&) {
                if(receiving && host()) {
                    notice="地图无法分享，请检查原稿、容量和赛道";
                    receiving=false;
                    dirty=true;
                } else if(receiving) close_room("房间地图校验失败，请检查内容和版本");
            }
        }
        if (!active()) return;
        local_vehicle=ctx.vehicle;
        auto current=now();
        if(download && current-download->progress>15s) {
            close_room("房间地图传输超时，请重新加入");
            return;
        }
        if (me>=0 && !route.campus.empty() && (ctx.world.campus()!=route.campus || ctx.world.map_revision()!=route.map_revision)) {
            fail("地图已切换，已离开房间");
            return;
        }
        if (host()) {
            for (int i=1;i<capacity;++i)
                if (room.players[i].offline && current>=expires[i]) disconnect(i);
            accept_one();
        }
        if (reconnecting()) {
            if (current>=retry_until) { fail("重连超时，请重新加入房间"); return; }
            if (links.empty() && current>=next_retry) {
                next_retry=current+500ms;
                dial(ctx);
            }
        }
        for (auto it=links.begin();it!=links.end();) {
            auto& link=**it;
            bool rejected=false;
            if(host() && link.waiting_map && package && link.sent_map<package->canonical.size() &&
               current-link.map_progress>15s) rejected=true;
            if (!rejected && link.pump(current,[&](const string& line){
                rejected=!receive(link,line,ctx,current);
                return !rejected;
            })) { ++it; continue; }
            if (!host()) {
                if (me<0 || rejected || loading || receiving || !destination.empty()) {
                    close_room(!notice.empty()?notice:receiving?"房间地图接收中断，请重新加入":
                               me<0?"未能加入，请检查邀请和游戏版本":"与房主的房间状态不一致");
                    return;
                }
                if (!reconnecting()) {
                    retry_until=current+grace;
                    next_retry=current+250ms;
                    dirty=true;
                    tracks={}; impulses.clear(); pings={};
                }
            } else if (link.seat>=0) {
                const int id=link.seat;
                // An incomplete lobby download is discarded by the guest.
                // Release that seat rather than reserving it for a lost ticket.
                if (rejected || (room.phase==Lobby && package && link.waiting_map && !link.resuming)) disconnect(id);
                else {
                    room.players[id].offline=true;
                    expires[id]=current+grace;
                    tracks[id]={}; pings[id].reset();
                    publish();
                }
            }
            it=links.erase(it);
        }
        if (ms(current,heartbeat)>2000) {
            heartbeat=current;
            for (auto& peer:links) if (peer->seat>=0) peer->queue("PING");
        }
        if (me<0 || receiving || !destination.empty() || route.campus.empty()) {
            if (host() && broadcast) snapshot(current);
            for (auto& peer:links) peer->flush();
            return;
        }
        auto& local=room.players[me];
        district_replay.clear();
        poses.clear();
        radar.clear();
        if (room.phase==Race) {
            if (!launch && !reported && !local.result) {
                if (!trial.isolated() || trial.active_route().route_code!=route.route_code ||
                    (trial.phase()!=TrialPhase::Countdown && trial.phase()!=TrialPhase::Racing &&
                     trial.phase()!=TrialPhase::Finished)) finish(-1);
                else if (!chasing() && trial.phase()==TrialPhase::Finished && current>=go)
                    finish(std::max(1,int(std::round(trial.last_finish_ms()))),&trial);
                else if (!reconnecting() && ms(current,sent)>=pose_period) { sent=current; send_pose(rider,trial.next_gate()); }
            }
            if (host()) {
                if (chasing()) chase_step(ctx.world,rider,current);
                else if (ms(current,go)>=limit_ms(route))
                    for (auto& p:room.players) if (p.here && !p.result) p.result=-1;
                if (room.settle(elapsed(current))) {
                    confirm_speed();
                    tracks={};
                    if (room.phase==Between && room.format==Blind) draw_route(ctx);
                    launch.reset();
                    publish();
                }
            }
            if (room.phase==Race) sample_peers(ctx.world,rider,current);
            if (chasing() && int(std::floor(ms(current,go)/1000))!=clock_label) {
                clock_label=int(std::floor(ms(current,go)/1000));
                dirty=true;
            }
        } else {
            cruise(rider,current);
            if (!reconnecting() && local.ready && accepted_version==room.version && (!eligible(ctx) || !unchanged(ctx))) ready(ctx,false);
            if (room.phase==Tuning) {
                auto left=int(std::ceil(ms(deadline,current)/1000));
                if (clock_label!=left) { clock_label=left; dirty=true; }
                if (host() && !waiting() && room.online() && (current>=deadline || room.startable())) start(ctx,current);
            }
        }
        if (host() && broadcast) snapshot(current);
        for (auto& link:links) link->flush();
    }

    bool back() {
        if(panel==Panel::Lobby && maps.empty()) return false;
        maps.clear();
        panel=Panel::Lobby;
        preview.reset();
        notice.clear();
        dirty=true;
        return true;
    }
    bool can_pick_route() const {
        return host() && room.phase==Lobby && room.format!=Blind && room.format!=District &&
               !waiting() && destination.empty();
    }
    void select(const string& id,const BudgetContext& ctx,string clipboard) {
        dirty=true;
        notice.clear();
        if(id=="back") {back();return;}
        if (!active()) {
            if(ctx.world.preview() && (id=="host" || id=="join") && !lookup(ctx.world.campus(),ctx.world.map_revision())) {
                notice="请先切换到内置地图再联机";
                return;
            }
            if(id=="prepare-host") {
                addresses=transport_->local_addresses();
                if(std::find(addresses.begin(),addresses.end(),"127.0.0.1")==addresses.end())
                    addresses.push_back("127.0.0.1");
                std::stable_partition(addresses.begin(),addresses.end(),[](const auto& a){return !a.starts_with("127.");});
                address=0;
                panel=Panel::Create;
                if(addresses.size()==1) notice="未找到可用局域网地址，可以创建仅本机房间";
            } else if(id.starts_with("net:") && panel==Panel::Create) {
                for(int i=0;i<int(addresses.size());++i)
                    if(addresses[i]==id.substr(4)) address=i;
            } else if(id=="preview-invite") {
                panel=Panel::Invite;
                preview=parse_invite(std::move(clipboard));
            } else if (id=="address") {
                addresses=transport_->local_addresses();
                if (addresses.empty()) addresses={"127.0.0.1"};
                address=(address+1)%int(addresses.size());
                if (addresses.size()==1) notice="当前只找到本机地址";
            } else if (id=="host") {panel=Panel::Lobby;open(ctx);}
            else if (id=="join") {
                if(panel==Panel::Invite && !preview) return;
                if(preview) clipboard=preview->text();
                preview.reset();
                panel=Panel::Lobby;
                join(ctx,std::move(clipboard));
            }
            return;
        }
        if(id=="ask-leave") {panel=Panel::Leave;return;}
        if (id=="leave") { close_room("已离开房间"); return; }
        if (me<0 || receiving || reconnecting() || !destination.empty() || route.campus.empty()) return;
        if (!maps.empty()) {
            for (const auto& [map,title]:maps) if (id=="map:"+map && map!=forzero::destination(ctx.world) &&
                host() && room.phase==Lobby && !waiting()) {
                if(auto split=map.find('@'); split!=string::npos) {
                    auto next=lookup(map.substr(0,split),map.substr(split+1));
                    if(next && next->deferred) {
                        if(compiling.valid()) {notice="上一张地图正在取消，请稍后再试";break;}
                        try {
                            compiling=std::async(std::launch::async,[next] {
                                auto result=resolve_local_map(next);
                                if(!shareable(result)) throw std::runtime_error("不支持分享");
                                return result;
                            });
                            receiving=true;
                        } catch(const std::exception&) {notice="无法开始校验本机地图";}
                        break;
                    }
                    if(!shareable(next)) {notice="地图不支持分享，请检查容量和赛道";break;}
                    pending=std::move(next);
                }
                destination=map;
            }
            maps.clear();
            return;
        }
        if (id=="cloak" && chasing() && room.format==Chase) {
            if (host()) cloak(me,now());
            else links.front()->queue("CLOAK "+to_string(room.version));
            return;
        }
        if (id=="retire") { finish(-1); return; }
        if (id=="copy") { notice="邀请已复制"; return; }
        if (room.phase==Race) return;
        if (room.phase==Tuning && now()>=deadline) return;
        if (id=="ready" && room.phase!=Done && (room.players[me].ready || eligible(ctx))) {
            ready(ctx,!room.players[me].ready);
            return;
        }
        if (!host()) return;
        if (id=="start" && room.phase!=Tuning && !waiting() && room.startable() && eligible(ctx) && unchanged(ctx)) {
            if (room.before_tuning()) {
                room.cap=room.random_budget?std::uniform_int_distribution<int>(room.minimum,room.maximum)(random):0;
                deadline=now()+std::chrono::seconds(room.seconds());
                room.phase=Tuning;
                room.reset_ready();
            } else start(ctx,now());
        } else if (id=="again" && room.phase==Done) {
            // A disconnect can be detected after the host has already pressed
            // Again. Retain every confirmed guest's states, not just offline seats.
            const bool keep_final=endpoint.speed && room.round==1;
            if (keep_final) {
                const auto done=state_payload(now());
                for (int i=1;i<capacity;++i)
                    if (room.players[i].here && room.players[i].speed==SpeedVerdict::Passed)
                        resume_states[i]="STATE "+to_string(i)+done;
            }
            room.phase=Lobby;
            room.round=0;
            room.hunter=-1;
            room.district={};
            room.cap=0;
            if (room.format==Blind) draw_route(ctx);
            for (auto& p:room.players) { bool offline=p.offline; p={p.here}; p.offline=offline; }
            room.reset_ready();
            if (keep_final) {
                const auto lobby=state_payload(now());
                for (int i=1;i<capacity;++i)
                    if (!resume_states[i].empty()) resume_states[i]+="\nSTATE "+to_string(i)+lobby;
            }
        } else if (room.phase==Lobby) {
            if (id=="speed") {
                if (room.format!=Single || room.count()!=1 || !links.empty() || waiting()) {
                    notice="保速挑战仅限单场，请在好友加入前切换";
                    return;
                }
                endpoint.speed=!endpoint.speed;
                endpoint.code=room_code();
                notice="邀请已更新，请重新复制";
            } else if (id=="format") {
                if (endpoint.speed) return;
                room.format=(room.format+1)%(District+1);
                if (room.format==District) {
                    const auto* d=scene();
                    const auto* c=d?find_official_course(ctx.courses,d->course,false,1):nullptr;
                    if (!c || room.count()>2 || !set_course(ctx,c->route.route_code)) {
                        room.format=Single;
                        notice="街区捉人需两人和支持的地图，已返回单场";
                    } else {
                        room.vehicle=VehicleId::Bike;
                        room.traffic=room.tuning=0;
                        room.collision=room.random_budget=room.illegal=false;
                        room.custom=-1;
                        room.budget=BudgetClass::Open;
                    }
                } else if (room.format==Single) room.vehicle=ctx.vehicle;
                if (room.format==Blind) draw_route(ctx);
                else if (room.format==Chase && ctx.selected) set_course(ctx,route_variant_code(*ctx.selected));
            }
            else if (room.format==District && id!="weather" && id!="mode") return;
            else if (id=="collision") room.collision=!room.collision;
            else if (id=="illegal") room.illegal=!room.illegal;
            else if (id=="random") {
                room.random_budget=!room.random_budget;
                room.minimum=300;
                room.maximum=room.budget==BudgetClass::Cap400?400:700;
                room.custom=-1;
            }
            else if (id=="custom") {
                if (!read_budget(std::move(clipboard),room)) {
                    notice="请复制整数或范围，如 550 或 0-300";
                    return;
                }
            }
            else if (id=="tuning") room.tuning=(room.seconds()+30)%210;
            else if (id=="mode") room.mode=(room.mode+1)%4;
            else if (id=="traffic") room.traffic=(room.traffic+1)%4;
            else if (id=="weather") {
                room.sky.mode=room.sky.sample().wet>=.32f?SkyMode::Clear:SkyMode::Showers;
                room.sky.phase=0;
            } else if(id=="sky") {
                room.sky=ctx.sky;
                room.sky.wind_clock=0;
                sky_origin=now();
            }
            else if (id=="budget") {
                room.custom=-1;
                if (room.random_budget) {
                    room.minimum=room.maximum==300?300:0;
                    room.maximum=room.minimum==0?300:700;
                } else room.budget=BudgetClass((int(room.budget)+1)%3);
            }
            else if (id=="route" && can_pick_route()) {
                if (!ctx.selected || !set_course(ctx,route_variant_code(*ctx.selected))) {
                    notice="这条路线无法同步，请另选带路线码的赛道";
                    return;
                }
            } else if (id=="import" && room.format!=Blind) {
                const auto last=clipboard.find_last_not_of(" \n\r\t");
                if (last==string::npos || last>=12000 || !set_course(ctx,clipboard.substr(0,last+1))) {
                    notice="请复制本图可用的完整 R1 路线码";
                    return;
                }
            } else return;
            room.cap=0;
            room.reset_ready();
            if (notice.empty()) notice="规则已更新，请全员重新准备";
        } else return;
        publish();
    }

    string conditions() const {
        const auto& s=room.sky;
        const auto weather=s.mode==SkyMode::Showers?"雨天（小雨）":s.mode==SkyMode::Rain?"雨天（大雨）":sky_label(s.mode);
        return s.time_label()+" "+weather+(s.wind.speed?
            " "+std::string(s.wind.label())+std::to_string(s.wind.speed)+"m/s"+(s.wind.gusts?"阵风":""):"");
    }
    string tuning_hud() const {
        const int left=std::max(0,int(std::ceil(ms(deadline,now())/1000)));
        return "限时改车  "+to_string(left)+" 秒  "+cap_label();
    }
    string cap_label() const {
        if (room.random_budget && room.before_tuning())
            return "随机 ¥"+to_string(room.minimum)+" 至 "+to_string(room.maximum);
        if (room.random_budget || room.custom>=0) return "预算 ¥"+to_string(room.limit());
        return room.limit()<0 ? "不限预算" : "预算 "+budget_class_label(room.budget);
    }
    JourneyPage page(const BudgetContext& ctx) const {
        JourneyPage page{"实时联机","2 至 4 人局域网同游与竞速",notice};
        page.format=JourneyPage::Lobby;
        auto add=[&](string title,string detail,string id,bool enabled=true) {
            page.rows.push_back({std::move(title),std::move(detail),std::move(id),enabled});
        };
        if (!active()) {
            if(panel==Panel::Create) {
                page.title="创建房间";
                page.subtitle="先选连接方式，确认后才开始监听";
                if(page.body.empty()) page.body=ctx.world.preview()?"会向访客临时分享本机地图。":"同一局域网的朋友可以使用房主邀请加入。";
                for(int i=0;i<int(addresses.size());++i) {
                    const bool loopback=addresses[i].starts_with("127.");
                    add((i==address?string("已选    "):"")+(loopback?"仅本机":"局域网")+"    "+addresses[i],
                        loopback?"仅这台设备上的其他客户端可以加入":"使用此网卡，同一局域网内可连接","net:"+addresses[i]);
                }
                add("确认创建","监听 "+addresses[address]+"，可在大厅复制邀请","host");
                add("取消","不创建房间","back");
                return page;
            }
            if(panel==Panel::Invite) {
                page.title="预览邀请";
                page.subtitle="确认加入后跟随房主切图，清空近期倒回与练习选段";
                if(preview) {
                    page.body=(preview->speed?string("保速挑战邀请"):string("普通房间邀请"))+
                        (preview->ip.starts_with("127.")?"    仅本机":"    局域网")+"\n"+preview->ip+":"+to_string(preview->port)+
                        "    房间码 "+preview->code+"\n地图由房主同步，缺少的玩家地图仅在房间内临时加载。";
                    add("确认加入","使用上方已核对的邀请连接","join");
                }
                add("重新粘贴邀请","从剪贴板读取，暂不连接","preview-invite");
                add("取消","留在当前地图","back");
                return page;
            }
            if (page.body.empty()) page.body="建房后复制邀请，朋友粘贴后加入。\n可以自由同游，也可全员准备后发车。";
            add("创建房间",ctx.world.preview()?"选择连接方式，临时分享本图":"选择局域网网卡或仅本机","prepare-host");
            add("粘贴邀请","先预览房间，再确认加入与切图","preview-invite");
            return page;
        }
        if(panel==Panel::Leave) {
            page.title=host()?"解散房间？":"离开房间？";
            page.subtitle="实时联机";
            page.body=host()?"房内所有人会断开连接，本场联机结束。":"将退出当前房间，临时地图会卸载。";
            if(room.phase==Race) page.body+="\n确认期间本轮仍在计时。";
            add("留在房间","保留当前连接","back");
            add(host()?"确认解散":"确认离开","结束本次连接","leave");
            return page;
        }
        if (!maps.empty()) {
            page.title="更换房间地图";
            page.body="换图后全员需要重新准备，邀请仍然有效";
            for (auto& [map,title]:maps) add(title,map.find('@')!=string::npos?"分享本机地图给房内好友":"切换到此地图","map:"+map,map!=forzero::destination(ctx.world));
            add("取消","","cancel");
            return page;
        }
        if (me<0 || receiving || !destination.empty() || route.campus.empty() || reconnecting()) {
            page.body=download?download->status():receiving?"正在校验房间地图":!destination.empty()?"正在加载房间地图  "+destination:
                reconnecting()?"正在重新连接房主，比赛继续计时":"正在连接房主";
            add(download?"取消接收并离开":"取消连接","","ask-leave");
            return page;
        }
        auto& p=room.players[me];
        page.title=room.phase==Tuning?tuning_hud():room.phase==Done?"比赛结束":room.phase==Between?"本轮成绩":room.phase==Race?"比赛进行中":"联机大厅";
        page.subtitle=route.name+"  "+formats[room.format]+"  "+to_string(room.count())+" 人";
        if(package) page.subtitle+=package->temporary?"  临时地图":"  本机地图";
        if (!route.official) page.subtitle+=string(route.reversed?"  反向":"  正向")+"  "+to_string(route.laps)+" 圈";
        if (!page.body.empty()) page.body+="\n";
        const string cap=cap_label();
        page.body+=string(room.vehicle==VehicleId::Bike?"自行车":"摩托车")+"    "+cap;
        page.body+=room.illegal?"    允许娱乐配件":"    禁用娱乐配件";
        if (room.before_tuning()) page.body+="\n限时改车 "+to_string(room.seconds())+" 秒";
        else if(room.phase==Lobby) page.body+="\n未开启限时改车";
        page.body+="\n"+conditions()+"    "+densities[room.traffic]+"车流";
        page.body+="\n驾驶"+string(modes[room.mode])+(room.collision?"    允许碰撞":"    关闭骑手碰撞");
        if (endpoint.speed)
            page.body+="\n保速挑战  首门后至少 "+to_string(speed_target(room.vehicle))+
                " km/h，按序过门，复位或倒回中断";
        if(room.phase==Race) page.body+="\n打开菜单时比赛仍在计时";
        if (room.phase==Tuning) {
            page.body+="\n";
            if (room.limit()>=0)
                page.body+="已用 ¥"+to_string(build_cost(ctx.vehicle,ctx.parts,BudgetClass::Open,ctx.tuning).total_price)+"  ";
            page.body+="超时未准备将使用原厂车";
        }
        if (room.round && room.phase!=Tuning) page.body+="  第 "+to_string(room.round)+" 轮";
        if (room.format==District) {
            if (room.phase==Between || room.phase==Done) page.body+="\n"+district_result();
            if (room.phase!=Done) {
                const auto& zones=scene()->zones;
                page.body+="\n"+name(chasing()?room.hunter:room.next_hunter())+" 捉人，跑者先行 4 秒，85 秒内撤离";
                page.body+="\n经过 "+string(zones[0].name)+" 或 "+zones[1].name+"，再从 "+zones[2].name+" 或 "+zones[3].name+" 撤离";
            }
        } else if (room.format==Chase && room.phase!=Done) {
            const int next=chasing()?room.hunter:room.next_hunter();
            page.body+=string(room.phase==Between?"\n下轮由":"\n由")+name(next)+" 捉人，其他人先走 6 秒，逃脱 120 秒获胜";
        }
        std::vector<int> order;
        for (int i=0;i<capacity;++i) if (room.players[i].here || room.players[i].result) order.push_back(i);
        page.members=page.body.size();
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return room.score(a)>room.score(b);});
        for (int id:order) {
            auto& player=room.players[id];
            page.body+="\n"+name(id)+(me==id?"（我） ":"  ");
            if (!player.here) page.body+="已离开  ";
            else if (player.offline) page.body+="重连中  ";
            else if(auto it=std::find_if(links.begin(),links.end(),
                [&](const auto& peer){return peer->seat==id && peer->waiting_map;});
                host() && room.phase==Lobby && it!=links.end()) {
                page.body+=package && (*it)->sent_map<package->canonical.size()
                    ?"正在发送地图 "+to_string((*it)->sent_map*100/package->canonical.size())+"%":"正在加载地图";
                continue;
            }
            if (room.round && room.phase!=Tuning) {
                if (player.result<0) page.body+="退赛";
                else if (!room.tag()) page.body+=player.result>0 ? seconds(player.result) : "骑行中";
                else if (room.format==District && !chasing()) page.body+=seconds(player.result);
                else if (room.hunter==id) page.body+=chasing()?"捉人中":player.result>0?"全部抓获":"未抓全";
                else page.body+=player.result==duration_ms?"逃脱":player.result>0?seconds(player.result)+"被抓":"逃跑中";
                if (endpoint.speed && player.result>0)
                    page.body+=player.speed==SpeedVerdict::Passed?"  保速达成":
                        player.speed==SpeedVerdict::Slow?"  失速":"  保速中断";
                page.body+="  "+to_string(player.wins)+" 胜  "+to_string(player.points)+" 分";
                if (room.phase==Done && (player.finishes || player.points) && room.score(id)==room.score(order.front())) page.body+="  冠军";
            }
            if (player.here && (room.phase==Lobby || room.phase==Between || room.phase==Tuning)) page.body+=player.ready?"  已准备":"  未准备";
        }
        if (room.phase!=Race && room.phase!=Tuning) {
            add("自由同游","收起大厅，骑行时仍可返回房间","cruise");
            if(!host()) add("跟上房主","在房主附近安全的路面集合","meet");
        }
        if (room.phase==Race) {
            if (chasing() && room.format==Chase && room.hunter!=me && !reported && !p.result) {
                const int t=elapsed(now());
                const bool ready=t>=0 && (p.cloak_start<0 || t-p.cloak_start>=cooldown_ms);
                add("静默滑行","隐藏远处雷达信号 4.5 秒，冷却 22 秒","cloak",ready);
            }
            if (!reported && !p.result) add("退出本轮","等待其他骑手完赛","retire");
        } else if (room.phase==Done) {
            if (host()) add("再来一场","保留房间和赛道，重新计分","again");
        } else {
            const bool ok=eligible(ctx);
            if (ctx.vehicle!=room.vehicle)
                add(room.vehicle==VehicleId::Bike?"切换到自行车":"切换到摩托车","车型与房主一致后可以准备","vehicle");
            add(p.ready?"取消准备":"准备",!ok?"请按房间要求调整车型或预算":room.before_tuning()?"同意进入限时改车，超时未准备使用原厂车":
                p.ready?"已锁定配装":room.phase==Tuning?"全员准备后立即发车":"使用当前配装参赛","ready",p.ready || ok);
            if (host() && room.phase!=Tuning) add(room.before_tuning()?"开始改车":room.phase==Between?"开始下一轮":"开始比赛",
                room.before_tuning()?"至少两人，全员准备后开始倒计时":"至少两人，全员准备后五秒发车","start",!waiting() && room.startable());
            if (host() && room.phase==Lobby) add("复制邀请",endpoint.text(),"copy");
            add("进入车库",p.ready?"取消准备后可调整配装":"调整后返回房间","garage",!p.ready);
            page.rules=int(page.rows.size());
            if(host() && room.phase==Lobby && room.format!=Blind && room.format!=District)
                add("选择路线",can_pick_route()?"前往赛事中心，确认后同步给全员":"请等待成员加载完成","route",can_pick_route());
            if (host() && room.phase==Lobby) {
                if (room.format==Single) add(endpoint.speed?"保速挑战  开":"保速挑战  关",
                    room.count()==1 && links.empty()?"切换后重新复制邀请，普通计时排名不变":"仅可在好友加入前切换",
                    "speed",room.count()==1 && links.empty());
                add("赛制  "+string(formats[room.format]),room.format==Blind?"三轮积分，每轮从本图内置赛道抽签":
                    room.format==Chase?"三轮捉人，靠近并保持视线即可抓获":
                    room.format==District?"两人换位各跑一轮，使用自行车，无车流和碰撞":
                    endpoint.speed?"保速挑战仅限单场":"点击切换赛制","format",!endpoint.speed);
                add("驾驶模式  "+string(modes[room.mode]),"点击切换，比赛结束后恢复个人设置","mode");
                add("天气  "+conditions(),"点击切换晴天和小雨","weather");
                if(room.format!=District) add("使用个人骑行环境","同步个人时刻、天气和风况","sky");
            }
            if (host() && room.phase==Lobby && room.format!=District) {
                add(cap,room.random_budget?"切换 0-300 或 300-700":"点击切换预算上限","budget");
                add("自定义预算","复制固定金额或随机范围，如 550 或 150-650，再点此处","custom");
                add(room.random_budget?"随机预算  开":"随机预算  关","每轮抽取额度，至少留 30 秒改车","random");
                add("限时改车  "+(room.seconds()?to_string(room.seconds())+" 秒":string("关闭")),
                    "点击切换时长，最长 180 秒","tuning");
                add(room.illegal?"娱乐配件  允许":"娱乐配件  禁用","点击切换，预算限制仍然生效","illegal");
                add(room.collision?"骑手碰撞  开":"骑手碰撞  关","点击切换骑手之间的碰撞","collision");
                add("车流  "+string(densities[room.traffic]),"点击切换密度","traffic");
                if (room.format!=Blind) {
                    add("导入路线码","复制当前地图的 R1 路线码后点击","import");
                }
                add("更换房间地图","好友将自动跟随，换图后需重新准备","maps",
                    !waiting());
            }
        }
        add(host()?"解散房间":"离开房间",host()?"本场联机将结束":"退出当前房间","ask-leave");
        return page;
    }
};

FriendsRoom::FriendsRoom()
    : FriendsRoom(lan::make_tcp_transport(),lan::make_steady_clock()) {}

FriendsRoom::FriendsRoom(std::shared_ptr<FriendsTransport> transport, std::shared_ptr<FriendsClock> clock)
    : impl_(std::make_unique<Impl>(
          transport?std::move(transport):lan::make_tcp_transport(),
          clock?std::move(clock):lan::make_steady_clock())) {}

FriendsRoom::~FriendsRoom()=default;
void FriendsRoom::bind_maps(const MapLibrary& library) { impl_->library=&library; }
LocalEntry FriendsRoom::pending_map() const { return impl_->pending; }
void FriendsRoom::show_maps(Maps maps) {
    if (impl_->host() && !impl_->waiting() && impl_->room.phase==Lobby && impl_->destination.empty()) {
        impl_->maps=std::move(maps);
        impl_->dirty=true;
    }
}
std::string FriendsRoom::begin_map_load() {
    auto& s=*impl_;
    if (s.loading || s.destination.empty()) return {};
    s.loading=true;
    return s.destination;
}
bool FriendsRoom::loading_map() const { return impl_->loading; }
bool FriendsRoom::accept_map(const MapWorldQuery& world) const { return impl_->accepts_map(world); }
void FriendsRoom::map_loaded(const BudgetContext& ctx) { impl_->loaded(ctx); }
void FriendsRoom::reconnect() {
    if (impl_->me>0 && !impl_->links.empty()) impl_->links.front()->reset();
}
bool FriendsRoom::reconnecting() const { return impl_->reconnecting(); }
FriendsRoom::ChaseResult FriendsRoom::chase_result() const {
    ChaseResult result;
    const auto& r=impl_->room;
    if (r.tag() && (r.phase==Between || r.phase==Done)) {
        if (r.format==District) result.caption=impl_->district_result();
        result.round=r.round;
        result.hunter=r.hunter;
        result.me=impl_->me;
        for (int i=0;i<capacity;++i) result.results[i]=r.players[i].result;
    }
    return result;
}
JourneyPage FriendsRoom::page(const BudgetContext& ctx) const { return impl_->page(ctx); }
bool FriendsRoom::back() { return impl_->back(); }
bool FriendsRoom::can_pick_route() const { return impl_->can_pick_route(); }
std::string FriendsRoom::selected_route() const { return route_variant_code(impl_->route); }
void FriendsRoom::select(const string& id,const BudgetContext& ctx,string text) { impl_->select(id,ctx,std::move(text)); }
string FriendsRoom::invite() const { return impl_->host()?impl_->endpoint.text():string{}; }
void FriendsRoom::update(const BudgetContext& ctx,const Rider& r,const TimeTrialSession& tt) { impl_->update(ctx,r,tt); }
std::optional<FriendsLaunch> FriendsRoom::take_launch() { return std::exchange(impl_->launch,{}); }
bool FriendsRoom::active() const { return impl_->active(); }
bool FriendsRoom::needs_update() const { return active() || impl_->compiling.valid() || impl_->abandoned.valid() || !impl_->closing.empty(); }
bool FriendsRoom::racing() const { return impl_->room.phase==Race; }
std::uint64_t FriendsRoom::speed_round() const {
    return racing() && impl_->endpoint.speed?std::uint64_t(impl_->room.version):0;
}
std::optional<SpeedResult> FriendsRoom::take_speed_result() { return std::exchange(impl_->award,{}); }
bool FriendsRoom::changed() { return std::exchange(impl_->dirty,false); }
Vec3 FriendsRoom::traffic_spawn() const { return impl_->route.start_pos; }
void FriendsRoom::observe_traffic(TrafficSystem& traffic) const {
    const auto& s=*impl_;
    if (!s.host() || !traffic.density()) return;
    std::array<TrafficVisitor,kCapacity-1> visitors;
    size_t count=0;
    const auto now=s.now();
    for(int i=1;i<kCapacity;++i) {
        const auto& track=s.tracks[i];
        if(!s.room.players[i].here || s.room.players[i].offline || track.samples.empty()) continue;
        // Display tracks intentionally lag. Contacts instead use the latest
        // accepted observation, extrapolated for at most two pose intervals.
        const auto& last=track.samples.back();
        const double age=ms(now,last.at);
        if(age>300.) continue;
        const auto& p=last.pose;
        auto position=p.position;
        const auto distance=p.speed*clamp(age,0.,2.*pose_period)*.001;
        position.x+=std::cos(p.heading)*distance;
        position.z+=std::sin(p.heading)*distance;
        visitors[count++]={i,position,p.heading,p.speed,p.vehicle==VehicleId::Trail,
                           last.at.time_since_epoch().count(),last.impacts,p.motion.lean,p.motion.stand,p.motion.tuck};
    }
    traffic.share_riders({visitors.data(),count});
}
bool FriendsRoom::sync_traffic(TrafficSystem& traffic,Rider& rider,double& seconds) {
    auto& s=*impl_;
    if (s.me<0 || s.room.phase==Race || s.loading || s.receiving ||
        !s.destination.empty() || s.route.campus.empty()) return false;
    auto& flow=s.flow;
    auto reset=[&](const CruiseFrame& start) {
        constexpr const char* modes[]{"off","sparse","standard","rush"};
        traffic.reset(modes[start.density],start.origin,false,start.heading,"course",3,start.seed,
                      -1,"",0,start.minute,true);
        rider.traffic={};
        seconds=0;
    };
    if (s.host()) {
        if (flow.density!=s.room.traffic) {
            flow.density=s.room.traffic;
            flow.seed=std::random_device{}()|1u;
            flow.origin=rider.position;
            flow.heading=rider.heading;
            flow.minute=environment().minute;
            reset(flow);
            flow.fleet=traffic.actors().size();
            s.flow_sent={};
        }
        const auto now=s.now();
        if (now-s.flow_sent>=100ms && std::any_of(s.links.begin(),s.links.end(),[](auto& p){
            return p->seat>=0 && !p->waiting_map && p->tx.size()<4096;
        })) {
            flow.seconds=seconds;
            flow.state.clear();
            if (traffic.density()) {
                flow.state=traffic.free_snapshot(rider,seconds);
                if (flow.state.empty() || flow.state.size()>CruiseFrame::limit) {
                    s.close_room("同游交通数据超出支持范围");
                    return false;
                }
            }
            const auto wire=flow.encode(s.room.version);
            for(auto& p:s.links) if(p->seat>=0 && !p->waiting_map) p->queue(wire,true);
            s.flow_sent=now;
        }
        return true;
    }
    if (auto next=std::exchange(s.pending_flow,{}); next && next->density==s.room.traffic) {
        if (flow.seed!=next->seed || flow.density!=next->density) reset(*next);
        if (traffic.actors().size()!=next->fleet ||
            (traffic.density() ? !traffic.apply_free_snapshot(rider,next->seconds,next->state) : !next->state.empty())) {
            s.close_room("同游交通数据与房主不一致，请核对版本和地图");
            return false;
        }
        seconds=next->seconds;
        flow=std::move(*next);
    } else if (flow.density!=s.room.traffic) {
        // Never show the guest's own fleet while waiting for the first update.
        if (flow.density!=-2) {
            traffic.reset("off",{},false);
            rider.traffic={};
            flow.density=-2;
        }
    }
    return true;
}
void FriendsRoom::set_skin(SkinPtr skin) { impl_->skin=std::move(skin); }
int FriendsRoom::seat() const { return impl_->me; }
int FriendsRoom::cap() const {
    auto& r=impl_->room;
    if (!active() || r.before_tuning() || r.phase==Done) return -1;
    return r.limit();
}
bool FriendsRoom::collision() const { return impl_->room.collision; }
bool FriendsRoom::allows_entertainment() const { return impl_->room.illegal; }
bool FriendsRoom::chasing() const { return impl_->chasing(); }
bool FriendsRoom::district() const { return impl_->room.format==District; }
bool FriendsRoom::locked() const { return impl_->locked(); }
const std::vector<Vec3>& FriendsRoom::radar() const { return impl_->radar; }
void FriendsRoom::send_contact(int seat,double x,double z) {
    if (!racing() || reconnecting()) return;
    auto current=impl_->now();
    impl_->contact(impl_->me,seat,impl_->elapsed(current),x,z,current);
}
std::vector<std::pair<int,Vec3>> FriendsRoom::take_contacts() { return std::exchange(impl_->impulses,{}); }
std::optional<FriendsRoom::Equipment> FriendsRoom::rival() const {
    const auto& s=*impl_;
    if (s.me<0 || s.local_vehicle!=s.room.vehicle) return {};
    int fastest=-1,ready=-1;
    for (int i=0;i<capacity;++i) {
        if (i==s.me) continue;
        const auto& p=s.room.players[i];
        if (!s.room.tag() && p.result>0 && (fastest<0 || p.result<s.room.players[fastest].result)) fastest=i;
        if (p.here && p.ready && p.result>=0 && ready<0) ready=i;
    }
    if (fastest<0 && ready<0) return {};
    const auto& p=fastest>=0?s.raced[fastest]:s.room.players[ready];
    return Equipment{p.parts,p.tuning};
}
std::optional<BikeParts> FriendsRoom::rival_parts() const {
    if(const auto r=rival()) return r->parts;
    return {};
}
RideSky FriendsRoom::environment() const {
    if(racing()) return impl_->room.sky.at_start();
    auto sky=impl_->room.sky;
    if(impl_->me>=0) sky.advance(std::max(0.,ms(impl_->now(),impl_->sky_origin))/1000.);
    return sky;
}
void FriendsRoom::retire() { impl_->finish(-1); }
void FriendsRoom::leave() { impl_->close_room("已离开房间"); }
const std::vector<RivalPose>& FriendsRoom::poses() const { return impl_->poses; }
const std::vector<RivalPose>& FriendsRoom::replay_poses() const {
    return racing() && impl_->room.format==District?impl_->district_replay:impl_->poses;
}
string FriendsRoom::hud() const {
    if (!active()) return {};
    auto& r=impl_->room;
    if (reconnecting()) return "正在重连  比赛继续计时";
    if (impl_->download) return impl_->download->status();
    if (impl_->receiving) return "正在校验房间地图";
    if (!impl_->destination.empty()) return "正在加载房间地图";
    if (impl_->me<0) return "正在连接房主";
    if (r.phase==Tuning) return impl_->tuning_hud()+"  F4 返回";
    if (!racing()) return "好友同游  "+to_string(r.count())+" 人  F4 返回";
    string label="第 "+to_string(r.round)+" 轮  "+name(impl_->me);
    int left=0;
    for (auto& p:r.players) left+=p.here && !p.result;
    if (chasing()) {
        const int t=std::max(0,impl_->elapsed(impl_->now()));
        const auto& p=r.players[impl_->me];
        if (r.format==District && !impl_->reported && !p.result) {
            const auto& zones=impl_->scene()->zones;
            const auto& d=r.district;
            const string clock=to_string(std::max(0,(district_limit-t+999)/1000))+" 秒  ";
            if (impl_->me==r.hunter) {
                if (t<district_lead) return "捉人者  再等 "+to_string((district_lead-t+999)/1000)+" 秒";
                if (d.trigger>=0 && t-d.at<clue_ms) return clock+"跑者经过 "+zones[d.trigger].name;
                return clock+"拦截跑者，守住出口";
            }
            const int first=d.trigger<0?0:2;
            return clock+(first?"撤离  ":"经过  ")+zones[first].name+" 或 "+zones[first+1].name;
        }
        if (p.result || impl_->reported) return p.result>0?"已被抓获，等待本轮结束":"已退赛，等待本轮结束";
        const string clock=to_string(std::max(0,(duration_ms-t+999)/1000))+" 秒";
        if (r.hunter==impl_->me) return t<head_start_ms?
            "捉人者  再等 "+to_string((head_start_ms-t+999)/1000)+" 秒":"捉人者  还剩 "+to_string(left-1)+" 人  "+clock;
        const int age=t-p.cloak_start;
        return "逃跑者  "+clock+(p.cloak_start<0 || age>=cooldown_ms?"  F4 静默":age<cloak_ms?"  静默中":"  冷却 "+to_string((cooldown_ms-age+999)/1000)+" 秒");
    }
    if (r.players[impl_->me].stock) label+="  原厂车";
    if (impl_->reported) label+="  等待 "+to_string(left)+" 人完赛";
    else label+="  "+to_string(left)+" 人骑行中";
    return label;
}
} // namespace forzero
