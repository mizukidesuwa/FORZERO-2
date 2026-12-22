#include "race/career.hpp"
#include "race/tuning_io.hpp"
#include "race/workshop_network.hpp"
#include "sim/part_labels.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <unordered_map>

namespace forzero {
namespace {
namespace fs = std::filesystem;
using J = JsonValue;
const auto str = J::make_string;
const auto num = J::make_number;
constexpr std::array modes{"off", "sparse", "standard", "rush"};
constexpr std::array traffic_labels{"无车流", "稀疏车流", "普通车流", "高峰车流"};
constexpr std::array bike_slots{"tyres", "gears", "brakes", "frame", "sprint"};
constexpr std::array trail_slots{"tyres", "gears", "suspension", "brakes", "traction"};
struct Layout {
    std::string_view code, revision, course, layout, suffix;
    std::uint32_t gates;
};
constexpr Layout catalog[]{
#include "race/career_layouts.inl"
};

struct Rejected : std::runtime_error { using std::runtime_error::runtime_error; };
void require(bool ok, const std::string& message) {
    if (!ok) throw Rejected(message);
}

std::string text(const J& value, const char* key) {
    const auto s = value.string_or(key, "");
    require(!s.empty() && static_cast<unsigned char>(s.front()) > ' ' && static_cast<unsigned char>(s.back()) > ' ' && s.find_first_of("\r\n\t") == s.npos,
            "文件字段无效，请检查 " + std::string(key));
    return s;
}
std::string hex(std::uint32_t n) {
    std::ostringstream out;
    out << std::hex << std::setw(8) << std::setfill('0') << n;
    return out.str();
}
std::string new_id() {
    std::random_device random;
    std::string id;
    for (int i = 0; i < 4; ++i) id += hex(random());
    return id;
}
J envelope(std::string format) {
    return J::make_object({{"format", str(std::move(format))}, {"schemaVersion", num(1)}});
}
void format(const J& value, const char* name) {
    require(value.string_or("format", "") == name && value.number_or("schemaVersion", 0) == 1,
            "文件类型或版本不兼容");
}
bool same(const J& a, const J& b) {
    if (a.type != b.type) return false;
    if (a.is_object()) {
        if (a.obj_val.size() != b.obj_val.size()) return false;
        for (const auto& [k,v] : a.obj_val) {
            const auto* field = b.find(k);
            if (!field || !same(v,*field)) return false;
        }
        return true;
    }
    if (a.is_array()) return std::equal(a.arr_val.begin(),a.arr_val.end(),b.arr_val.begin(),b.arr_val.end(),same);
    return a.str_val == b.str_val && a.num_val == b.num_val && a.bool_val == b.bool_val;
}

struct Fingerprint {
    std::uint32_t hash = 2166136261u;
    void add(double n) {
        auto rounded = static_cast<std::int64_t>(std::floor(n * 100 + .5));
        hash = (hash ^ static_cast<std::uint32_t>(rounded)) * 16777619u;
    }
    void gate(const RouteGate& g) {
        add(g.pos.x); add(g.pos.z); add(g.forward.x); add(g.forward.z); add(g.rise);
    }
};

std::uint32_t timing_hash(const CustomRoute& route) {
    Fingerprint fp;
    fp.add(route.length_m);
    for (const auto& gate : route.gates) {
        fp.gate(gate);
        fp.add(gate.half_width);
    }
    return fp.hash;
}

// route-layout.js hashes full geometry, including every intermediate vertex.
std::string workshop_layout(const WorkshopRoute& w, const CustomRoute& r) {
    Fingerprint fp;
    fp.add(r.length_m);
    fp.add((w.path.size()-1) * r.laps + 1);
    for (int lap = 0; lap < r.laps; ++lap) {
        for (size_t i = lap ? 1 : 0; i < w.path.size(); ++i) {
            auto p = w.path[r.reversed ? w.path.size()-1-i : i].p;
            fp.add(p.x); fp.add(p.z);
        }
    }
    const auto& gates = r.reversed ? w.reverse_gates : w.gates;
    size_t next = 0;
    for (int lap = 0; lap < r.laps; ++lap) {
        for (size_t i = lap ? 1 : 0; i < gates.size(); ++i) {
            const auto& g = r.gates.at(next++);
            fp.add(gates[i].distance + lap * w.path.back().distance);
            fp.gate(g);
            fp.add(-g.half_width); fp.add(g.half_width);
        }
    }
    return hex(fp.hash);
}

std::vector<std::string> fields(const std::string& value, char separator) {
    std::istringstream stream(value);
    std::vector<std::string> result;
    for (std::string item; std::getline(stream,item,separator); ) result.push_back(item);
    return result;
}

J reference(const std::string& code, const std::string& revision) {
    const auto tokens = fields(code,'.');
    const bool network = tokens.size() == 7 && tokens[2] == "n";
    require(code.size() <= 12288 && (network || (tokens.size()==6 && tokens[2]=="f")) && tokens[0]=="R1"
            && tokens[5].size()==1 && tokens[5][0]>='1' && tokens[5][0]<='3', "请先选择内置赛道或工坊路线");
    J edges = J::make_array();
    if (network) for (auto item : fields(tokens[6],',')) {
        require(item.ends_with("~1"), "不支持这段道路的方向");
        item.resize(item.size()-2);
        for (auto i = item.find("%2E"); i != item.npos; i = item.find("%2E")) item.replace(i,3,".");
        edges.arr_val.push_back(J::make_object({{"id", str(item)}, {"direction",num(1)}}));
    }
    return J::make_object({{"schemaVersion",num(1)}, {"campus",str(tokens[1])}, {"source",str(network?"network":"fixed")},
        {"id", network ? J{} : str(tokens[3])}, {"seed",J{}}, {"networkRevision", network ? str(tokens[3]) : J{}},
        {"edges",std::move(edges)}, {"variant",J::make_object({{"direction",str(tokens[4])},{"laps",num(tokens[5][0]-'0')}})},
        {"mapRevision",str(revision)}});
}

std::string route_key(const J& ref, bool base = false) {
    const auto& variant = ref.at("variant");
    const auto laps = variant.at("laps").as_number();
    require(laps==1 || laps==2 || laps==3,"圈数不正确");
    const bool fixed = ref.at("source").as_string() == "fixed";
    const auto direction = base ? "forward" : text(variant,"direction");
    std::string key = "1|" + text(ref,"campus") + "|" + text(ref,"source") + "|"
        + text(ref,fixed ? "id" : "networkRevision") + "|" + direction + "|"
        + (base ? "1" : std::to_string(static_cast<int>(laps))) + "|";
    bool first = true;
    for (const auto& edge : ref.at("edges").as_array()) {
        require(edge.at("direction").as_number() == 1, "请检查道路方向");
        if (!first) key += ',';
        first = false;
        key += text(edge,"id") + ":1";
    }
    return key;
}

struct Course {
    CustomRoute route;
    std::string layout, id, suffix;
};
WorkshopRoute build_workshop(const J& ref, const std::string& campus, const std::string& revision) {
    const auto& edges = ref.at("edges").as_array();
    require(!edges.empty() && edges.size()<=1024,"工坊路线长度不符");
    auto data = parse_json_file("assets/maps/" + campus + "/workshop.json");
    require(text(data,"revision") == text(ref,"networkRevision") && text(data,"mapRevision") == revision, "工坊路网版本不同");
    std::unordered_map<std::string,const J*> roads;
    for (const auto& e : data.at("edges").as_array()) roads.emplace(text(e,"id"),&e);
    std::vector<std::string> nodes, ids;
    for (const auto& edge : edges) {
        auto id = text(edge,"id");
        const auto& road = *roads.at(id);
        if (nodes.empty()) nodes.push_back(text(road,"from"));
        require(nodes.back()==text(road,"from"), "路线中有未连接的道路");
        nodes.push_back(text(road,"to"));
        ids.push_back(id);
    }
    auto workshop = WorkshopNetwork(data).build(nodes);
    require(workshop.status==WorkshopRoute::Status::Ready && ids==workshop.edges, "无法按原来的顺序还原道路");
    return workshop;
}

Course resolve(const BudgetContext& ctx, const J& ref) {
    const auto& campus = ctx.world.campus();
    const auto& revision = ctx.world.map_revision();
    require(ref.at("schemaVersion").as_number() == 1 && text(ref,"campus") == campus,
            "请先前往挑战单指定的地图 " + text(ref,"campus"));
    require(text(ref,"mapRevision") == revision, "挑战所需的地图版本不同");
    const auto& variant = ref.at("variant");
    const auto direction = text(variant,"direction");
    bool reverse = direction == "reverse";
    const double laps = variant.at("laps").as_number();
    require((reverse || direction == "forward") && (laps==1 || laps==2 || laps==3), "方向或圈数不正确");
    const auto& source = ref.at("source").as_string();
    const auto& edges = ref.at("edges").as_array();
    require((source=="fixed" && edges.empty()) || (source=="network" && !edges.empty() && edges.size()<=1024),
            "无法重建这条路线");
    for (const auto& c : ctx.courses) {
        if (c.laps != laps || c.reverse != reverse) continue;
        auto local = reference(c.route.route_code,revision);
        if (route_key(local) != route_key(ref)) continue;
        for (const auto& entry : catalog) {
            if (entry.code != c.route.route_code || entry.revision != revision) continue;
            require(entry.gates == timing_hash(c.route), "计时门与原赛道不符");
            return {c.route,std::string(entry.layout),std::string(entry.course),std::string(entry.suffix)};
        }
    }
    require(source == "network", "当前地图找不到指定赛道");
    auto workshop = build_workshop(ref,campus,revision);
    std::uint32_t hash = 2166136261u;
    for (unsigned char ch : route_key(ref,true)) hash = (hash ^ ch) * 16777619u;
    auto course = "network-" + hex(hash);
    auto route = workshop.make_trial(ctx.world, course,"工坊挑战",reverse,static_cast<int>(laps));
    return {route,workshop_layout(workshop,route),course,direction+":"+std::to_string(route.laps)+":day:none"};
}

std::string environment(const Course& course, bool rain, int traffic) {
    const auto& r = course.route;
    const auto seed = "traffic:1:"+r.campus+":"+course.id+":"+course.suffix;
    return (traffic ? "env3|" : "env2|") + to_json_string(J::make_array({
        str(r.campus),str(course.id),str(r.reversed?"reverse":"forward"),num(r.laps),str(rain?"rain":"day"),
        str(modes.at(traffic)),traffic ? str(seed) : J{},J::make_bool(true),J{}}));
}

struct Verified {
    Course course;
    VehicleId vehicle;
    bool rain;
    int traffic;
};

Verified verify(J& c, const BudgetContext& ctx, bool create=false) {
    format(c,"BudgetChallenge");
    text(c,"challengeId");
    auto revision = text(c,"mapRevision");
    require(text(c,"rulesRevision")=="ride-controls-v8", "装车规则版本不同");
    auto vehicle = text(c,"vehicle");
    require(vehicle=="bike" || vehicle=="trail","暂不支持挑战单中的车型");
    auto limit = c.at("budgetLimit").as_number();
    require(limit>0 && limit<=9007199254740991. && std::floor(limit)==limit,"预算必须为正整数元");
    auto ref = c.at("routeRef");
    if (ref.is_string()) ref = reference(ref.as_string(),revision);
    if (!ref.has("mapRevision")) ref.set("mapRevision",str(revision));
    require(text(ref,"mapRevision")==revision, "挑战与路线的地图版本不符");
    auto course = resolve(ctx,ref);
    if (ref.has("layout")) require(text(ref,"layout")==course.layout, "路线与计时门不符");
    if (!create) require(text(c,"layout")==course.layout,"赛道布局与挑战单不符");
    ref.set("layout",str(course.layout));
    c.set("routeRef",ref);
    c.set("layout",str(course.layout));
    if (create) c.set("environmentKey",str(environment(course,ctx.rain,ctx.traffic)));
    const auto key = text(c,"environmentKey");
    for (bool rain : {false,true}) for (int tier = 0; tier<4; ++tier)
        if (key == environment(course,rain,tier)) return {std::move(course),parse_vehicle_id(vehicle),rain,tier};
    throw Rejected("无法还原挑战单上的天气、车流或碰撞设置");
}

int cost(VehicleId vehicle, const BikeParts& parts, double limit,const DrivingTuning& tuning) {
    require(sanitize_parts(vehicle,parts)==parts, "有配件不属于这辆车");
    if(tuning.assembly) {
        const auto kit=resolve_assembly(*tuning.assembly);
        require(kit.rideable && kit.parts==parts && tuning.assembly->vehicle==vehicle && valid_assembly(*tuning.assembly),
                "请检查装车清单");
    }
    const auto budget = build_cost(vehicle,parts,BudgetClass::Open,tuning);
    require(!budget.illegal, "请在车库换下违规配件");
    require(budget.total_price<=limit, "已超预算，请在车库调整配装");
    return budget.total_price;
}
J encode_parts(VehicleId vehicle, const BikeParts& parts) {
    const auto& slots = vehicle==VehicleId::Bike ? bike_slots : trail_slots;
    auto result = J::make_object();
    for (int i=0; i<5; ++i) result.set(slots[i],str(parts.slot(i)));
    return result;
}
BikeParts decode_parts(VehicleId vehicle, const J& value) {
    const auto& slots = vehicle==VehicleId::Bike ? bike_slots : trail_slots;
    require(value.as_object().size()==5,"成绩需要五个配件槽位");
    BikeParts parts;
    for (int i=0; i<5; ++i) parts.slot(i) = text(value,slots[i]);
    return parts;
}

J conditions(const J& c) {
    J snapshot=J::make_object();
    for (auto key : {"challengeId","layout","mapRevision","environmentKey","vehicle","budgetLimit","rulesRevision"})
        snapshot.set(key,c.at(key));
    snapshot.set("mapId",c.at("routeRef").at("campus"));
    snapshot.set("routeKey",str(route_key(c.at("routeRef"))));
    return snapshot;
}

int validate_result(const J& entry, const J& row) {
    format(row,"ChallengeResult");
    const auto& c=entry.at("challenge");
    const auto& snapshot=row.at("snapshot");
    const auto expected=conditions(c);
    for (const auto& [key,value] : expected.as_object())
        require(same(snapshot.at(key),value),"成绩与挑战条件不符");
    text(snapshot,"attemptId"); text(snapshot,"participantId"); text(snapshot,"gameVersion");
    double time = row.at("timeMs").as_number();
    require(time>0 && time<=9007199254740991.,"完赛时间无效");
    if (text(c.at("routeRef"),"source")=="network") {
        double metres = std::clamp(std::round(entry.at("length").as_number()*1000)/1000,0.,60000.);
        require(time<=std::max(60.,std::ceil(metres/300.))*60000,"工坊比赛已超时");
    }
    const auto& splits=row.at("splitsMs").as_array();
    require(!splits.empty() && splits.size()==entry.at("gates").as_number() && splits.back().as_number()==time,
            "分段数量或终点时间不符");
    double previous=-1;
    for (const auto& split : splits) {
        require(split.as_number()>=0 && split.as_number()>previous,"分段时间必须依次增加");
        previous=split.as_number();
    }
    auto vehicle=parse_vehicle_id(text(c,"vehicle"));
    const auto tuning=read_tuning(snapshot,vehicle);
    if(const auto* saved=snapshot.find("tuning"))
        require(same(*saved,write_tuning(tuning)),"成绩中的调校或组装清单无效");
    return cost(vehicle,decode_parts(vehicle,snapshot.at("parts")),c.at("budgetLimit").as_number(),tuning);
}

const J* find_entry(const J& archive, const std::string& id) {
    for (const auto& entry : archive.at("entries").as_array())
        if (text(entry.at("challenge"),"challengeId")==id) return &entry;
    return nullptr;
}

void append_row(J& archive,const std::string& id,const J& row) {
    auto entries=archive.at("entries");
    for (auto& entry : entries.arr_val) {
        if (text(entry.at("challenge"),"challengeId")!=id) continue;
        validate_result(entry,row);
        auto results=entry.at("results");
        for (const auto& existing : results.arr_val) {
            const auto& a=existing.at("snapshot");
            const auto& b=row.at("snapshot");
            if (text(a,"attemptId")==text(b,"attemptId") && text(a,"participantId")==text(b,"participantId")) {
                require(same(row,existing),"成绩有冲突，已保留原记录");
                return;
            }
        }
        results.arr_val.push_back(row);
        entry.set("results",std::move(results));
        archive.set("entries",std::move(entries));
        return;
    }
    throw Rejected("请先导入原挑战单");
}

void write_file(const fs::path& path,const J& data) {
    fs::create_directories(path.parent_path());
    auto temp = path;
    temp += ".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out << to_json_string(data) << '\n';
    out.close();
    require(!out.fail(),"无法写入文件，请检查存储空间");
    fs::rename(temp,path);
}

std::string minutes(double ms) {
    const auto ticks = std::llround(ms);
    std::ostringstream label;
    label << ticks/60000 << ":" << std::setfill('0') << std::setw(2) << ticks/1000%60
          << "." << std::setw(3) << ticks%1000;
    return label.str();
}

std::string vehicle_name(VehicleId id) { return id==VehicleId::Bike ? "自行车" : "摩托车"; }
std::string price(int n) { return std::to_string(n) + " 元"; }
std::string summary(const J& entry) {
    const auto& c=entry.at("challenge");
    const auto traffic=entry.at("traffic").as_number();
    require(traffic>=0 && traffic<4 && std::floor(traffic)==traffic,"无法识别车流设置");
    return vehicle_name(parse_vehicle_id(text(c,"vehicle"))) + "  " + to_json_string(c.at("budgetLimit"))
        + " 元  " + (entry.at("rain").as_bool()?"雨天":"晴天") + "  " + traffic_labels.at(static_cast<size_t>(traffic));
}

std::optional<BudgetComparison> leaderboard(JourneyPage& page,const J& entry,const BudgetContext& ctx,const std::string& compare) {
    std::optional<BudgetComparison> comparison;
    struct Rank { const J* row; double time; int total; };
    std::vector<Rank> ranks;
    int rejected=0;
    for (const auto& row : entry.at("results").as_array()) {
        try {
            ranks.push_back({&row,row.at("timeMs").as_number(),validate_result(entry,row)});
        } catch (const std::exception&) { ++rejected; }
    }
    std::stable_sort(ranks.begin(),ranks.end(),[](auto a,auto b){return a.time<b.time;});
    size_t place=0;
    for (size_t i=0;i<ranks.size();++i) {
        const auto& rank=ranks[i];
        const auto& snapshot=rank.row->at("snapshot");
        const auto rider=text(snapshot,"participantId");
        if (!i || ranks[i-1].time!=rank.time) place=i+1;
        const auto id="compare:"+std::to_string(i);
        page.rows.push_back({"第 "+std::to_string(place)+" 名  "+minutes(rank.time),rider.substr(0,8)+"  "+price(rank.total),id});
        if ((compare.empty() && !i) || compare==id) {
            const auto v=parse_vehicle_id(text(snapshot,"vehicle"));
            const auto parts=decode_parts(v,snapshot.at("parts"));
            auto& body=page.body;
            const bool mine=ctx.vehicle==v;
            const auto tuning=read_tuning(snapshot,v);
            if (mine) comparison=BudgetComparison{parts,tuning};
            body+="\n第 "+std::to_string(place)+" 名  "+minutes(rank.time)+(mine?"    我的配装 → 榜单配装":"    榜单配装");
            if (tuning.assembly || (mine && ctx.tuning.assembly)) {
                if (mine) body+="\n"+price(build_cost(v,ctx.parts,BudgetClass::Open,ctx.tuning).total_price)+" → ";
                else body+="\n";
                body+=price(rank.total)+"    进入车库查看完整配装";
                continue;
            }
            for (int slot=0;slot<5;++slot) {
                auto label=[&](const std::string& k){return part_labels::part_name(v,slot,k)+" "+price(part_price(v,slot,k));};
                body+="\n";
                if (mine) body+=label(ctx.parts.slot(slot))+" → ";
                body+=label(parts.slot(slot));
            }
        }
    }
    if (rejected) page.body+="\n有 "+std::to_string(rejected)+" 条成绩未通过校验，未计入排名。";
    return comparison;
}
} // namespace

std::optional<BudgetComparison> BudgetChallenges::comparison(const BudgetContext& ctx) const {
    JourneyPage page;
    const auto* entry=find_entry(archive_,selected_id_);
    if (!entry || compare_id_.empty()) return {};
    return leaderboard(page,*entry,ctx,compare_id_);
}

void BudgetChallenges::load(const std::string& save_root) {
    *this = {};
    directory_=fs::path(save_root)/"challenges";
    archive_=envelope("BudgetChallengeArchive");
    archive_.set("entries",J::make_array());
    try {
        fs::create_directories(directory_/"inbox");
        auto path=directory_/"archive.json";
        if (fs::exists(path)) {
            auto saved=parse_json_file(path.string());
            format(saved,"BudgetChallengeArchive");
            participant_=text(saved,"participantId");
            for (const auto& entry : saved.at("entries").as_array()) {
                const auto& c=entry.at("challenge");
                format(c,"BudgetChallenge");
                text(c,"challengeId"); text(c.at("routeRef"),"campus"); text(entry,"name");
                require(c.at("budgetLimit").as_number()>0 && entry.at("gates").as_number()>=2 &&
                        entry.at("length").as_number()>0,"挑战档案不完整");
                conditions(c);
                summary(entry);
                entry.at("results").as_array();
            }
            selected_id_=saved.string_or("selectedId","");
            archive_=std::move(saved);
        } else participant_=new_id();
    } catch (const std::exception&) {
        notice_="无法读取挑战档案，已保留原文件。";
        read_only_=true;
    }
}

void BudgetChallenges::persist(J next) {
    require(!read_only_ && !directory_.empty(),"挑战档案不可写");
    next.set("participantId",str(participant_));
    write_file(directory_/"archive.json",next);
    archive_=std::move(next);
    selected_id_=archive_.string_or("selectedId","");
}

JourneyPage BudgetChallenges::page(const BudgetContext& ctx) const {
    JourneyPage p{"预算挑战","与好友在相同条件下比拼配装和用时",notice_};
    if (read_only_ || archive_.is_null()) return p;
    if (!p.body.empty()) p.body+="\n";
    const auto* entry=find_entry(archive_,selected_id_);
    if (entry) {
        const auto& c=entry->at("challenge");
        const auto& ref=c.at("routeRef");
        auto v=parse_vehicle_id(text(c,"vehicle"));
        std::string reason;
        if (text(ref,"campus")!=ctx.world.campus()) reason="请先前往 "+text(ref,"campus");
        else if (v!=ctx.vehicle) reason="请在车库换成"+vehicle_name(v);
        else {
            try { cost(v,ctx.parts,c.at("budgetLimit").as_number(),ctx.tuning); }
            catch (const Rejected& e) { reason=e.what(); }
        }
        p.subtitle=text(*entry,"name")+"    "+summary(*entry);
        const int total = build_cost(ctx.vehicle,ctx.parts,BudgetClass::Open,ctx.tuning).total_price;
        p.body+="当前配装 "+price(total);
        if (v==ctx.vehicle) {
            double left=c.at("budgetLimit").as_number()-total;
            p.body+=(left>=0 ? "    还可用 " : "    超预算 ")+to_json_string(num(std::abs(left)))+" 元";
        }
        if (!reason.empty()) p.body+="    "+reason;
        p.rows.push_back({"开始挑战",reason.empty()?"单独排名，完整完赛后可导出成绩":reason,"begin",reason.empty()});
    } else p.body+="先选好赛道和车型，在车库调整配件，再创建挑战单。";
    p.rows.push_back({"调整预算",price(limit_)+"    创建新挑战时生效","limit"});
    const bool can_issue=ctx.selected && !ctx.selected->route_code.empty();
    p.rows.push_back({"创建挑战单",can_issue?ctx.selected->name+"    "+vehicle_name(ctx.vehicle)+"    "+price(limit_):"请先选择赛道","issue",can_issue});
    p.rows.push_back({"导入挑战或成绩","把收到的 JSON 文件放入 challenges 下的 inbox 文件夹","import"});
    if (entry) p.rows.push_back({"导出挑战单","文件写入 challenges 下的 outbox 文件夹","export"});
    if (archive_.has("lastResult")) p.rows.push_back({"导出最近成绩","文件写入 challenges 下的 outbox 文件夹","result"});
    if (entry) leaderboard(p,*entry,ctx,compare_id_);
    for (const auto& saved : archive_.at("entries").as_array()) {
        const auto id=text(saved.at("challenge"),"challengeId");
        p.rows.push_back({(id==selected_id_?"已选  ":"")+text(saved,"name"),summary(saved)+"    "+id.substr(0,8),"pick:"+id});
    }
    return p;
}

bool career_route_available(const std::string& code,const std::string& campus,const std::string& revision) {
    if (!code.starts_with("R1."+campus+".") || campus.empty() ||
        campus.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=campus.npos) return false;
    for (const auto& entry : catalog)
        if (entry.code==code && entry.revision==revision) return true;
    try {
        const auto ref=reference(code,revision);
        if (text(ref,"source")!="network") return false;
        const auto& variant=ref.at("variant");
        const auto dir=text(variant,"direction");
        if (dir!="forward" && dir!="reverse") return false;
        const auto w=build_workshop(ref,campus,revision);
        return w.loop || variant.at("laps").as_number()==1;
    } catch (const std::exception&) { return false; }
}

std::optional<CustomRoute> resolve_career_route(const std::string& code,MapWorldQuery& world,
                                                const std::vector<OfficialCourse>& courses,std::string* layout) {
    try {
        BudgetContext ctx{world,courses,nullptr,VehicleId::Bike,{},false,0};
        auto result=resolve(ctx,reference(code,world.map_revision()));
        if(layout) *layout=std::move(result.layout);
        return std::move(result.route);
    } catch (const std::exception&) { return std::nullopt; }
}

std::optional<BudgetLaunch> BudgetChallenges::select(const std::string& id,const BudgetContext& ctx) {
    if (read_only_ || archive_.is_null()) return {};
    notice_.clear();
    compare_id_.clear();
    try {
        if (id=="limit") limit_=limit_==400?700:400;
        else if (id.starts_with("compare:")) compare_id_=id;
        else if (id.starts_with("pick:")) {
            require(find_entry(archive_,id.substr(5)),"找不到挑战单");
            auto next=archive_;
            next.set("selectedId",str(id.substr(5)));
            persist(std::move(next));
        } else if (id=="issue" || id=="import") {
            auto next=archive_;
            auto merge=[&](J c, bool create) {
                const auto validated=verify(c,ctx,create);
                const auto& route=validated.course.route;
                const auto key=text(c,"challengeId");
                if (const auto* entry=find_entry(next,key))
                    require(same(entry->at("challenge"),c),"挑战单有冲突，已保留原记录");
                else {
                    auto entries=next.at("entries");
                    entries.arr_val.push_back(J::make_object({{"challenge",std::move(c)},{"results",J::make_array()},
                        {"name",str(create && !ctx.selected->name.empty() ? ctx.selected->name : route.name)},{"gates",num(route.gates.size())},{"length",num(route.length_m)},
                        {"rain",J::make_bool(validated.rain)},{"traffic",num(validated.traffic)}}));
                    next.set("entries",std::move(entries));
                }
                next.set("selectedId",str(key));
            };
            if (id=="issue") {
                require(ctx.selected,"请先选择赛道");
                const auto& route=*ctx.selected;
                auto c=envelope("BudgetChallenge");
                auto ref=reference(route.route_code,route.map_revision);
                ref.set("variant",J::make_object({{"direction",str(route.reversed?"reverse":"forward")},{"laps",num(route.laps)}}));
                c.set("challengeId",str(new_id()));
                c.set("routeRef",ref);
                c.set("mapRevision",str(route.map_revision));
                c.set("vehicle",str(vehicle_id_name(ctx.vehicle)));
                c.set("budgetLimit",num(limit_));
                c.set("rulesRevision",str("ride-controls-v8"));
                merge(std::move(c),true);
            } else {
                std::vector<J> files;
                for (const auto& file : fs::directory_iterator(directory_/"inbox")) {
                    if (!file.is_regular_file() || file.path().extension()!=".json") continue;
                    require(file.file_size()<=1024*1024,"挑战文件过大");
                    files.push_back(parse_json_file(file.path().string()));
                }
                require(!files.empty(),"请将挑战单或成绩文件放入存档目录中 challenges 下的 inbox 文件夹");
                int skipped=0;
                for (const auto& file : files) {
                    if (file.string_or("format","")=="ChallengeResult") continue;
                    const auto* ref=file.find("routeRef");
                    if (ref && ref->is_object() && text(*ref,"campus")!=ctx.world.campus()) {
                        ++skipped;
                        continue;
                    }
                    merge(file,false);
                }
                for (const auto& file : files) {
                    if (file.string_or("format","")!="ChallengeResult") continue;
                    if (text(file.at("snapshot"),"mapId")!=ctx.world.campus()) {
                        ++skipped;
                        continue;
                    }
                    const auto key=text(file.at("snapshot"),"challengeId");
                    const auto* entry=find_entry(next,key);
                    require(entry,"请先导入原挑战单");
                    auto challenge=entry->at("challenge");
                    verify(challenge,ctx);
                    append_row(next,key,file);
                    next.set("selectedId",str(key));
                }
                require(skipped<int(files.size()),"请先前往挑战单指定的地图，再导入文件。");
                if (skipped) notice_="有 "+std::to_string(skipped)+" 份其他地图的文件未导入。";
            }
            persist(std::move(next));
            notice_+=id=="issue"?"已创建挑战，发车前可以在车库调整配装。":"已核对并合并文件，重复成绩只保留一份。";
        } else if (id=="result" || id=="export") {
            const bool result=id=="result";
            const auto name=result?"FORZERO-ChallengeResult.json":"FORZERO-BudgetChallenge.json";
            const auto* entry=find_entry(archive_,selected_id_);
            require(result ? archive_.has("lastResult") : entry!=nullptr,"找不到可导出的记录");
            write_file(directory_/"outbox"/name,result?archive_.at("lastResult"):entry->at("challenge"));
            notice_="已导出到 outbox 文件夹  "+std::string(name);
        } else if (id=="begin") {
            require(!active(),"请先结束当前挑战");
            const auto* entry=find_entry(archive_,selected_id_);
            require(entry,"请先选择挑战单");
            auto c=entry->at("challenge");
            auto verified=verify(c,ctx);
            require(ctx.vehicle==verified.vehicle,"请在车库选择"+vehicle_name(verified.vehicle));
            const auto limit=c.at("budgetLimit").as_number();
            cost(ctx.vehicle,ctx.parts,limit,ctx.tuning);
            auto budget=limit==400?BudgetClass::Cap400:limit==700?BudgetClass::Cap700:BudgetClass::Open;
            course_id_=verified.course.id;
            traffic_suffix_=verified.course.suffix;
            running_id_=selected_id_;
            verified.course.route.name=text(*entry,"name");
            launch_=BudgetLaunch{std::move(verified.course.route),ctx.vehicle,ctx.parts,verified.rain,verified.traffic,budget,ctx.tuning};
            activate_retry();
            return launch_;
        }
    } catch (const Rejected& e) { notice_=e.what(); }
      catch (const fs::filesystem_error&) { notice_="无法读写挑战文件，请检查存档目录。"; }
      catch (const std::exception&) { notice_="无法读取挑战单或成绩，请检查文件格式和地图。"; }
    return {};
}

bool BudgetChallenges::activate_retry() {
    if (!launch_) return false;
    attempt_id_=new_id();
    return true;
}

void BudgetChallenges::cancel() {
    attempt_id_.clear();
    running_id_.clear();
    launch_.reset();
}

std::string BudgetChallenges::finish(const RunRecord& run) {
    if (!active() || !launch_) return "当前没有进行中的挑战";
    const auto attempt=std::exchange(attempt_id_,{});
    try {
        const auto& frozen=*launch_;
        require(run.route_id==frozen.route.id && run.campus==frozen.route.campus && run.vehicle==frozen.vehicle
            && run.parts==frozen.parts && run.tuning==frozen.tuning.value_or(DrivingTuning{}) && run.weather==(frozen.rain?"rain":"day")
            && run.budget_class==budget_class_name(frozen.budget),"发车条件已改变，本次成绩未计入挑战");
        const auto* entry=find_entry(archive_,running_id_);
        require(entry,"未找到本次挑战");
        auto snapshot=conditions(entry->at("challenge"));
        snapshot.set("attemptId",str(attempt));
        snapshot.set("participantId",str(participant_));
        snapshot.set("gameVersion",str("FORZERO 2"));
        snapshot.set("parts",encode_parts(frozen.vehicle,frozen.parts));
        if(frozen.tuning && !frozen.tuning->is_neutral()) snapshot.set("tuning",write_tuning(*frozen.tuning));
        auto result=envelope("ChallengeResult");
        result.set("snapshot",std::move(snapshot));
        result.set("timeMs",num(run.time_ms));
        J splits=J::make_array();
        for (auto split : run.splits_ms) splits.arr_val.push_back(num(split));
        result.set("splitsMs",std::move(splits));
        auto next=archive_;
        append_row(next,running_id_,result);
        next.set("lastResult",result);
        next.set("selectedId",str(running_id_));
        persist(std::move(next));
        notice_="挑战完赛  "+minutes(run.time_ms)+"    已保存成绩";
    } catch (const Rejected& e) { notice_=e.what(); }
      catch (const std::exception&) { notice_="未能保存挑战成绩，请检查存档目录。"; }
    return notice_;
}

} // namespace forzero
