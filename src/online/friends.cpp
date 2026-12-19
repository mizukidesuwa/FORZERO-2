#include "online/friends_transport.hpp"
#include "online/friends.hpp"

#include <array>
#include <deque>
#include <iomanip>
#include <random>
#include <sstream>
#include <tuple>

namespace forzero {
namespace {
using namespace lan;
using namespace std::chrono_literals;
using std::string;
using std::to_string;
constexpr int capacity=4;
constexpr double pose_period=1000./15;
enum Phase { Lobby, Race, Between, Done };
enum Format { Single, BestOfThree, League };
constexpr int rounds[]={1,3,5};
constexpr const char* formats[]={"单场决胜","三局两胜","五轮积分赛"};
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

struct Player {
    bool here=false,ready=false;
    int result=0,wins=0,points=0,finishes=0,total=0;
    BikeParts parts{};
};
struct State {
    int version=1,phase=Lobby,format=Single,round=0,traffic=0,mode=0;
    bool rain=false;
    BudgetClass budget=BudgetClass::Open;
    VehicleId vehicle=VehicleId::Bike;
    std::array<Player,capacity> players{};
    int count() const {
        return int(std::count_if(players.begin(),players.end(),[](auto& p){return p.here;}));
    }
    bool startable() const {
        return (phase==Lobby || phase==Between) && count()>=2 &&
            std::all_of(players.begin(),players.end(),[](auto& p) { return !p.here || p.ready; });
    }
    void reset_ready() {
        ++version;
        for (auto& p:players) p.ready=false;
    }
    auto score(int i) const {
        auto& p=players[i];
        return std::make_tuple(format==League?p.points:p.wins,format==League?p.wins:p.points,p.finishes,-p.total);
    }

    // FORZERO-6 server/room-rules.cjs tally and settle. Equal times share rank.
    bool settle() {
        if (phase!=Race) return false;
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
bool read_build(std::istringstream& in,const State& room,BikeParts& build) {
    for (int i=0;i<5;++i) if (!(in>>build.slot(i))) return false;
    return sanitize_parts(room.vehicle,build)==build && summarize_budget(room.vehicle,build,room.budget).valid;
}
struct Track {
    struct Sample { Time at; RivalPose pose; };
    std::deque<Sample> samples;
    void push(const RivalPose& p,Time now) {
        if (!samples.empty()) {
            auto& last=samples.back();
            if (ms(now,last.at)>2000 || std::hypot(p.position.x-last.pose.position.x,p.position.z-last.pose.position.z)>12)
                samples.clear();
            else if (last.at==now) samples.pop_back();
        }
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
        return out;
    }
};

// Saved workshop routes carry the forward, one-lap R1 code; direction and
// lap count belong to the chosen launch, not the stored workshop entry.
string variant_code(const CustomRoute& selected) {
    auto code=selected.route_code;
    if (!selected.official && code.find(".n.")!=string::npos) {
        auto pos=code.find(".forward.1.");
        if (pos!=string::npos)
            code.replace(pos,11,string(selected.reversed?".reverse.":".forward.")+to_string(selected.laps)+".");
    }
    return code;
}
int limit_ms(const CustomRoute& route) {
    if (route.route_code.find(".n.")==string::npos) return 20*60000;
    const auto metres=clamp(std::round(route.length_m*1000)/1000,0,60000);
    return std::max(60,int(std::ceil(metres*60/18000)))*60000;
}

} // namespace

struct FriendsRoom::Impl {
    Socket listener;
    std::vector<std::unique_ptr<Link>> links;
    std::vector<string> addresses{"127.0.0.1"};
    int address=0, me=-1, accepted_version=0;
    Endpoint endpoint;
    State room;
    string notice;
    CustomRoute route;
    std::optional<FriendsLaunch> launch;
    BikeParts parts;
    std::array<BikeParts,capacity> raced;
    VehicleId local_vehicle=VehicleId::Bike;
    Time go{},sent{},heartbeat{};
    bool dirty=false, broadcast=false, reported=false;
    std::array<Track,capacity> tracks{};
    std::vector<RivalPose> poses;

    bool host() const { return listener.fd!=invalid; }
    bool active() const { return host() || !links.empty(); }
    void publish() { dirty=broadcast=true; }
    void fail(string why) {
        listener.reset();
        links.clear();
        room={};
        poses.clear();
        tracks={};
        me=-1;
        accepted_version=0;
        launch.reset();
        dirty=true;
        broadcast=false;
        notice=std::move(why);
    }
    bool set_course(const BudgetContext& ctx,const string& code) {
        auto built=resolve_career_route(code,ctx.world,ctx.courses);
        if (!built || built->gates.size()<2 || variant_code(*built)!=code) return false;
        built->route_code=code;
        if (!built->official && ctx.selected && variant_code(*ctx.selected)==code && !ctx.selected->name.empty())
            built->name=ctx.selected->name;
        route=std::move(*built);
        return true;
    }
    bool eligible(const BudgetContext& ctx) const {
        return ctx.vehicle==room.vehicle && sanitize_parts(ctx.vehicle,ctx.parts)==ctx.parts &&
            summarize_budget(ctx.vehicle,ctx.parts,room.budget).valid;
    }
    void open(const BudgetContext& ctx) {
        if (!ctx.selected || !set_course(ctx,variant_code(*ctx.selected))) {
            notice="请先按 L 选一条内置或工坊赛道";
            return;
        }
        if (!endpoint.set(addresses[address],0) || !listener.listen_at(endpoint)) {
            fail("无法创建房间，请检查所选地址");
            return;
        }
        endpoint.code=room_code();
        me=0;
        room.players[me].here=true;
        room.traffic=ctx.traffic;
        room.rain=ctx.rain;
        room.vehicle=ctx.vehicle;
        publish();
    }
    void join(const BudgetContext& ctx,string message) {
        if (!endpoint.parse(std::move(message))) {
            notice="请先复制房主发来的完整二代邀请";
            return;
        }
        auto peer=std::make_unique<Link>();
        if (!peer->dial(endpoint)) {
            fail("连接失败，请检查地址和房间码");
            return;
        }
        peer->queue("HELLO "+endpoint.code+" "+ctx.world.campus()+" "+ctx.world.map_revision());
        links.push_back(std::move(peer));
    }
    void accept_one() {
        if (links.size()>=8) return;
        sockaddr_in addr{};
        socklen_t len=sizeof(addr);
        auto fd=accept(listener.fd,reinterpret_cast<sockaddr*>(&addr),&len);
        if (fd==invalid) return;
        if (!local(addr.sin_addr)) { close_socket(fd); return; }
        auto peer=std::make_unique<Link>();
        if (peer->open(fd)) links.push_back(std::move(peer));
    }
    void snapshot(Time now) {
        std::ostringstream out;
        out<<" "<<room.version<<" "<<room.phase<<" "<<room.format<<" "<<room.round<<" "
           <<room.traffic<<" "<<room.rain<<" "<<int(room.budget)<<" "<<int(room.vehicle)<<" "<<room.mode
           <<" "<<int(clamp(ms(go,now),0,5000))<<" "<<route.route_code;
        for (auto& p:room.players) {
            out<<" "<<p.here<<" "<<p.ready<<" "<<p.result<<" "<<p.wins<<" "<<p.points<<" "<<p.finishes<<" "<<p.total;
            if (p.ready) for (int i=0;i<5;++i) out<<" "<<p.parts.slot(i);
        }
        const auto data=out.str();
        for (auto& link:links) if (link->seat>=0) link->queue("STATE "+to_string(link->seat)+data);
        broadcast=false;
    }

    void kickoff(const BudgetContext& ctx,int delay) {
        for (int i=0;i<capacity;++i) raced[i]=room.players[i].parts;
        // Keep the clock, gates and route identity identical. Stagger only the
        // start positions across the first gate if the road has enough space.
        auto grid=route;
        const auto& gate=grid.gates.front();
        int index=0;
        for (int i=0;i<me;++i) index+=room.players[i].here;
        const double lane=(index-(room.count()-1)*.5)*1.45;
        const auto x=grid.start_pos.x+gate.side.x*lane,z=grid.start_pos.z+gate.side.z*lane;
        if (std::abs(lane)+.7<=gate.half_width && ctx.world.safe_to_ride(x,z,false,false)) {
            grid.start_pos.y+=ctx.world.ride_elevation(x,z)-ctx.world.ride_elevation(grid.start_pos.x,grid.start_pos.z);
            grid.start_pos.x=x;
            grid.start_pos.z=z;
        }
        launch=FriendsLaunch{{std::move(grid),room.vehicle,parts,room.rain,room.traffic,room.budget},
            std::max(1,int(std::round(delay*.12))),room.mode?std::optional{RideMode(room.mode-1)}:std::nullopt};
        reported=false;
        tracks={};
        poses.clear();
        dirty=true;
    }
    bool receive_state(Link& link,std::istringstream& in,const BudgetContext& ctx,Time now) {
        State next;
        int id,budget,vehicle,delay;
        string code;
        if (!(in>>id>>next.version>>next.phase>>next.format>>next.round>>next.traffic>>next.rain
                >>budget>>vehicle>>next.mode>>delay>>code) || next.mode<0 || next.mode>3 ||
            id<1 || id>=capacity || (me>=0 && me!=id) || next.version<room.version || next.version>1000000000 ||
            next.phase<Lobby || next.phase>Done || next.format<Single || next.format>League ||
            next.round<0 || next.round>rounds[next.format] || next.traffic<0 || next.traffic>3 ||
            budget<0 || budget>int(BudgetClass::Open) || vehicle<0 || vehicle>1 || delay<0 || delay>5000) return false;
        next.budget=BudgetClass(budget);
        next.vehicle=VehicleId(vehicle);
        for (auto& p:next.players) {
            if (!(in>>p.here>>p.ready>>p.result>>p.wins>>p.points>>p.finishes>>p.total) ||
                p.result<-1 || p.result>12120000 || p.wins<0 || p.points<0 || p.finishes<0 || p.total<0) return false;
            if (p.ready && (!p.here || !read_build(in,next,p.parts))) return false;
        }
        if (!end(in) || !next.players[id].here || !next.players[0].here) return false;
        if (me<0 && next.phase!=Lobby) return false;
        const bool starting=next.phase==Race && room.phase!=Race;
        if (starting && (me<0 || accepted_version!=room.version || !room.players[id].ready ||
            !room.startable() || next.version!=room.version+1 ||
            next.round!=room.round+1 || next.vehicle!=room.vehicle || next.budget!=room.budget ||
            next.traffic!=room.traffic || next.rain!=room.rain || next.format!=room.format || next.mode!=room.mode ||
            code!=route.route_code || !eligible(ctx) || ctx.parts!=parts || next.players[id].parts!=parts)) return false;
        if (me<0 || code!=route.route_code) {
            if (next.phase!=Lobby || !set_course(ctx,code)) return false;
        }
        room=next;
        me=link.seat=id;
        dirty=true;
        notice.clear();
        if (starting) {
            go=now+std::chrono::milliseconds(delay);
            kickoff(ctx,delay);
        }
        return true;
    }
    void ready(const BudgetContext& ctx,bool enable) {
        accepted_version=enable?room.version:0;
        if (enable) parts=ctx.parts;
        if (host()) {
            room.players[me].ready=enable;
            room.players[me].parts=parts;
            publish();
        } else {
            std::ostringstream out;
            out<<"READY "<<room.version<<" "<<enable;
            if (enable) for (int i=0;i<5;++i) out<<" "<<parts.slot(i);
            links.front()->queue(out.str());
        }
    }
    void finish(int result) {
        if (reported || room.phase!=Race) return;
        reported=true;
        if (host()) { room.players[me].result=result; publish(); }
        else links.front()->queue("RESULT "+to_string(room.version)+" "+to_string(result));
    }

    bool command(Link& peer,std::istringstream& in,const string& op,Time now) {
        if (peer.seat<0) {
            string key,map,revision;
            if (op!="HELLO" || !(in>>key>>map>>revision) || !end(in) || key!=endpoint.code) return false;
            if (room.phase!=Lobby || room.count()==capacity || map!=route.campus || revision!=route.map_revision) {
                peer.queue(room.phase!=Lobby ? "BUSY" : room.count()==capacity ? "FULL" : "MAP "+route.campus);
                peer.flush();
                return false;
            }
            for (int i=1;i<capacity;++i) if (!room.players[i].here) {
                peer.seat=i;
                room.players[i].here=true;
                publish();
                return true;
            }
            return false;
        }
        int version;
        if (!(in>>version)) return false;
        if (version!=room.version) return true;
        auto& p=room.players[peer.seat];
        if (op=="READY" && (room.phase==Lobby || room.phase==Between)) {
            bool enable;
            if (!(in>>enable)) return false;
            if (enable && !read_build(in,room,p.parts)) return false;
            if (!end(in)) return false;
            if (enable!=p.ready) { p.ready=enable; publish(); }
            return true;
        }
        if (op=="RESULT" && room.phase==Race) {
            int duration;
            if (!(in>>duration) || !end(in)) return false;
            if (p.result) return true;
            if (duration!=-1 && (duration<1 || duration>limit_ms(route)+120000 || now<go || ms(now,go)>=limit_ms(route))) return false;
            p.result=duration;
            publish();
            return true;
        }
        return false;
    }

    bool receive(Link& peer,const string& line,const BudgetContext& ctx,Time now) {
        if (line=="PING") return peer.seat>=0;
        std::istringstream in(line);
        string op;
        if (!(in>>op)) return false;
        if (op=="POSE" && peer.seat>=0) {
            int version,id;
            if (!(in>>version>>id) || id<0 || id>=capacity || id==me || (host() && id!=peer.seat)) return false;
            if (version!=room.version || room.phase!=Race || !room.players[id].here || room.players[id].result) return true;
            RivalPose p;
            auto& a=p.position;
            if (!(in>>a.x>>a.y>>a.z>>p.heading>>p.speed>>p.travel>>p.steering>>p.progress) || !end(in) ||
                !(std::abs(a.x)<100000 && std::abs(a.y)<100000 && std::abs(a.z)<100000 &&
                  std::abs(p.heading)<1e6 && std::abs(p.speed)<1000 && std::abs(p.travel)<1e7 &&
                  std::abs(p.steering)<100 && p.progress>=0 && p.progress<=route.gates.size())) return false;
            p.vehicle=room.vehicle;
            p.name=name(id);
            p.paint=paints[id];
            p.side={-std::sin(p.heading),0,std::cos(p.heading)};
            tracks[id].push(p,now);
            if (host()) for (auto& other:links)
                if (other->seat>=0 && other->seat!=id) other->queue(line,true);
            return true;
        }
        if (host()) return command(peer,in,op,now);
        if (op=="STATE") return receive_state(peer,in,ctx,now);
        if (op=="FULL") notice="房间已有四人";
        if (op=="BUSY") notice="比赛已经开始，请等待房主重开";
        if (op=="MAP") {
            string map;
            if (in>>map && map.size()<=24 && map.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==string::npos)
                notice="请先切换到房主的地图并确认版本一致  "+map;
        }
        return false;
    }
    void send_pose(const Rider& rider,int gate) {
        auto& p=rider.position;
        std::ostringstream wire;
        wire<<std::setprecision(10)<<"POSE "<<room.version<<" "<<me<<" "<<p.x<<" "<<p.y<<" "<<p.z<<" "
            <<rider.heading<<" "<<rider.speed<<" "<<rider.travel<<" "<<rider.steering<<" "<<gate;
        for (auto& other:links) if (other->seat>=0) other->queue(wire.str(),true);
    }
    void disconnect(int id) {
        if (id<0) return;
        auto& p=room.players[id];
        if (room.phase==Lobby) p={};
        else {
            p.here=p.ready=false;
            if (!p.result) p.result=-1;
            if (room.phase==Between && room.count()<2) room.phase=Done;
        }
        notice=name(id)+" 已离开";
        publish();
    }
    void update(const BudgetContext& ctx,const Rider& rider,const TimeTrialSession& trial) {
        if (!active()) return;
        local_vehicle=ctx.vehicle;
        auto now=Clock::now();
        if (me>=0 && (ctx.world.campus()!=route.campus || ctx.world.map_revision()!=route.map_revision)) {
            fail("地图已切换，已离开房间");
            return;
        }
        if (host()) accept_one();
        for (auto it=links.begin();it!=links.end();) {
            auto& link=**it;
            if (link.pump(now,[&](const string& line){return receive(link,line,ctx,now);})) { ++it; continue; }
            if (!host()) {
                fail(!notice.empty()?notice:me<0?"未能加入，请检查房间邀请和地图版本":"与房主的连接已断开");
                return;
            }
            disconnect(link.seat);
            it=links.erase(it);
        }
        if (me<0) return;
        if (ms(now,heartbeat)>2000) {
            heartbeat=now;
            for (auto& peer:links) if (peer->seat>=0) peer->queue("PING");
        }
        auto& local=room.players[me];
        poses.clear();
        if (room.phase==Race) {
            if (!launch && !reported) {
                if (!trial.isolated() || trial.active_route().route_code!=route.route_code ||
                    (trial.phase()!=TrialPhase::Countdown && trial.phase()!=TrialPhase::Racing &&
                     trial.phase()!=TrialPhase::Finished)) finish(-1);
                else if (trial.phase()==TrialPhase::Finished && now>=go)
                    finish(std::max(1,int(std::round(trial.last_finish_ms()))));
                else if (ms(now,sent)>=pose_period) { sent=now; send_pose(rider,trial.next_gate()); }
            }
            if (host() && ms(now,go)>=limit_ms(route))
                for (auto& p:room.players) if (p.here && !p.result) p.result=-1;
            if (host() && room.settle()) { launch.reset(); publish(); }
            if (room.phase==Race) for (int i=0;i<capacity;++i) {
                auto& p=room.players[i];
                if (i!=me && p.here && !p.result && tracks[i].visible(now))
                    poses.push_back(tracks[i].sample(now));
            }
        } else if (local.ready && accepted_version==room.version && (!eligible(ctx) || parts!=ctx.parts)) ready(ctx,false);
        if (host() && broadcast) snapshot(now);
        for (auto& link:links) link->flush();
    }

    void select(const string& id,const BudgetContext& ctx,string clipboard) {
        dirty=true;
        notice.clear();
        if (!active()) {
            if (id=="address") {
                addresses=interfaces();
                address=(address+1)%int(addresses.size());
                if (addresses.size()==1) notice="当前只找到本机地址";
            } else if (id=="host") open(ctx);
            else if (id=="join") join(ctx,std::move(clipboard));
            return;
        }
        if (id=="leave") { fail("已离开房间"); return; }
        if (me<0) return;
        if (id=="retire") { finish(-1); return; }
        if (id=="copy") { notice="邀请已复制"; return; }
        if (room.phase==Race) return;
        if (id=="ready" && room.phase!=Done && (room.players[me].ready || eligible(ctx))) {
            ready(ctx,!room.players[me].ready);
            return;
        }
        if (!host()) return;
        if (id=="start" && room.startable() && eligible(ctx) && ctx.parts==parts) {
            ++room.version;
            ++room.round;
            room.phase=Race;
            for (auto& p:room.players) p.result=p.here?0:(p.result?-1:0);
            go=Clock::now()+5s;
            kickoff(ctx,5000);
        } else if (id=="again" && room.phase==Done) {
            room.phase=Lobby;
            room.round=0;
            for (auto& p:room.players) p={p.here};
            room.reset_ready();
        } else if (room.phase==Lobby) {
            if (id=="format") room.format=(room.format+1)%3;
            else if (id=="mode") room.mode=(room.mode+1)%4;
            else if (id=="traffic") room.traffic=(room.traffic+1)%4;
            else if (id=="weather") room.rain=!room.rain;
            else if (id=="budget") room.budget=BudgetClass((int(room.budget)+1)%3);
            else if (id=="route") {
                if (!ctx.selected || !set_course(ctx,variant_code(*ctx.selected))) {
                    notice="请先按 L 选择一条内置或工坊赛道";
                    return;
                }
            } else return;
            room.reset_ready();
            notice="规则已更新，请全员重新准备";
        } else return;
        publish();
    }

    JourneyPage page(const BudgetContext& ctx) const {
        JourneyPage page{"好友联机","二至四人局域网竞速",notice};
        auto add=[&](string title,string detail,string id,bool enabled=true) {
            page.rows.push_back({std::move(title),std::move(detail),std::move(id),enabled});
        };
        if (!active()) {
            if (page.body.empty()) page.body="请先进入同一地图。跨设备建房请选局域网地址。";
            add("创建房间",ctx.selected && !ctx.selected->route_code.empty() ? ctx.selected->name : "请先按 L 选择内置或工坊赛道","host");
            add("加入房间","从剪贴板读取好友发来的完整邀请","join");
            add("房主地址  "+addresses[address],address?"点击切换本机网卡":"仅本机，点击切换局域网地址","address");
            return page;
        }
        if (me<0) {
            page.body="正在连接房主";
            add("取消连接","","leave");
            return page;
        }
        auto& p=room.players[me];
        page.title=room.phase==Done?"比赛结束":room.phase==Between?"本轮成绩":room.phase==Race?"比赛进行中":"好友房间";
        page.subtitle=route.name+"  "+formats[room.format]+"  "+to_string(room.count())+" 人";
        if (!route.official) page.subtitle+=string(route.reversed?"  反向":"  正向")+"  "+to_string(route.laps)+" 圈";
        if (!page.body.empty()) page.body+="\n";
        page.body+=string(room.vehicle==VehicleId::Bike?"自行车":"摩托车")+"  "+budget_class_label(room.budget)
            +"  "+(room.rain?"雨天":"晴天")+"  车流"+densities[room.traffic]+"  驾驶"+modes[room.mode];
        if (room.round) page.body+="  第 "+to_string(room.round)+" 轮";
        std::vector<int> order;
        for (int i=0;i<capacity;++i) if (room.players[i].here || room.players[i].result) order.push_back(i);
        std::stable_sort(order.begin(),order.end(),[&](int a,int b){return room.score(a)>room.score(b);});
        for (int id:order) {
            auto& player=room.players[id];
            page.body+="\n"+name(id)+(me==id?"（我）":"  ");
            if (!player.here) page.body+="已离开  ";
            if (room.round) {
                page.body+=player.result>0 ? seconds(player.result) : player.result<0?"退赛":"骑行中";
                page.body+="  "+to_string(player.wins)+" 胜  "+to_string(player.points)+" 分";
                if (room.phase==Done && player.finishes && room.score(id)==room.score(order.front())) page.body+="  冠军";
            }
            if (player.here && (room.phase==Lobby || room.phase==Between)) page.body+=player.ready?"  已准备":"  未准备";
        }
        if (room.phase==Race) {
            if (!reported) add("退出本轮","等待其他骑手完赛","retire");
        } else if (room.phase==Done) {
            if (host()) add("再来一场","保留房间和赛道，重新计分","again");
        } else {
            const bool ok=eligible(ctx);
            if (ctx.vehicle!=room.vehicle)
                add(room.vehicle==VehicleId::Bike?"切换到自行车":"切换到摩托车","车型与房主一致后可以准备","vehicle");
            add(p.ready?"取消准备":"准备",!ok?"请按房间要求调整车型或预算":p.ready?"已锁定配装":"使用当前配装参赛","ready",p.ready || ok);
            if (host()) add(room.phase==Between?"开始下一轮":"开始比赛","至少两人，全员准备后五秒发车","start",room.startable());
            if (host() && room.phase==Lobby) add("复制邀请",endpoint.text(),"copy");
            add("前往车库","调整配装后按 F4 返回房间","garage",!p.ready);
            if (host() && room.phase==Lobby) {
                add("赛制  "+string(formats[room.format]),"点击切换赛制","format");
                add("驾驶模式  "+string(modes[room.mode]),"点击切换，比赛结束后恢复个人设置","mode");
                add("预算  "+budget_class_label(room.budget),"所有人的配装都要符合预算","budget");
                add(room.rain?"天气  雨天":"天气  晴天","点击切换天气","weather");
                add("车流  "+string(densities[room.traffic]),"点击切换密度","traffic");
                add("更换赛道","按 L 选线后返回此处确认","route",ctx.selected && !ctx.selected->route_code.empty());
            }
        }
        add(host()?"解散房间":"离开房间",host()?"本场联机将结束":"退出当前房间","leave");
        return page;
    }
};

FriendsRoom::FriendsRoom():impl_(std::make_unique<Impl>()) {}
FriendsRoom::~FriendsRoom()=default;
JourneyPage FriendsRoom::page(const BudgetContext& ctx) const { return impl_->page(ctx); }
void FriendsRoom::select(const string& id,const BudgetContext& ctx,string text) { impl_->select(id,ctx,std::move(text)); }
string FriendsRoom::invite() const { return impl_->host()?impl_->endpoint.text():string{}; }
void FriendsRoom::update(const BudgetContext& ctx,const Rider& r,const TimeTrialSession& tt) { impl_->update(ctx,r,tt); }
std::optional<FriendsLaunch> FriendsRoom::take_launch() { return std::exchange(impl_->launch,{}); }
bool FriendsRoom::active() const { return impl_->active(); }
bool FriendsRoom::racing() const { return impl_->room.phase==Race; }
bool FriendsRoom::changed() { return std::exchange(impl_->dirty,false); }
Vec3 FriendsRoom::traffic_spawn() const { return impl_->route.start_pos; }
std::optional<BikeParts> FriendsRoom::rival_parts() const {
    const auto& s=*impl_;
    if (s.me<0 || s.local_vehicle!=s.room.vehicle) return {};
    int fastest=-1,ready=-1;
    for (int i=0;i<capacity;++i) {
        if (i==s.me) continue;
        const auto& p=s.room.players[i];
        if (p.result>0 && (fastest<0 || p.result<s.room.players[fastest].result)) fastest=i;
        if (p.here && p.ready && p.result>=0 && ready<0) ready=i;
    }
    if (fastest>=0) return s.raced[fastest];
    if (ready>=0) return s.room.players[ready].parts;
    return {};
}
void FriendsRoom::retire() { impl_->finish(-1); }
void FriendsRoom::leave() { impl_->fail("已离开房间"); }
const std::vector<RivalPose>& FriendsRoom::poses() const { return impl_->poses; }
string FriendsRoom::hud() const {
    if (!active()) return {};
    auto& r=impl_->room;
    if (impl_->me<0) return "正在连接房主";
    if (!racing()) return "好友房间  "+to_string(r.count())+" 人  F4 返回";
    string label="第 "+to_string(r.round)+" 轮  "+name(impl_->me);
    int left=0;
    for (auto& p:r.players) left+=p.here && !p.result;
    if (impl_->reported) label+="  等待 "+to_string(left)+" 人完赛";
    else label+="  "+to_string(left)+" 人骑行中";
    return label;
}
} // namespace forzero
