#include "race/career.hpp"
#include "core/atomic_file.hpp"
#include "race/route_store.hpp"
#include "race/tuning_io.hpp"
#include "sim/part_labels.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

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

using Rejected = RouteError;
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
constexpr int kChallengeSchema = 2;
constexpr auto kChallengeRules = "forzero-2-competition-v1";
constexpr auto kChallengeGame = "FORZERO 2";
constexpr auto kChallengeFile = "archive-v2.json";

J envelope(std::string format) {
    return J::make_object({{"format", str(std::move(format))}, {"schemaVersion", num(kChallengeSchema)}});
}
void format(const J& value, const char* name) {
    require(value.string_or("format", "") == name && value.number_or("schemaVersion", 0) == kChallengeSchema,
            "文件类型或版本不兼容");
}
void check_challenge(const J& c) {
    format(c,"BudgetChallenge");
    require(text(c,"rulesRevision")==kChallengeRules, "挑战规则版本不同，无法同榜");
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

std::string environment(const ResolvedRoute& course, bool rain, int traffic) {
    const auto& r = course.route;
    const auto seed = "traffic:1:"+r.campus+":"+course.course_id+":"+course.traffic_suffix;
    return (traffic ? "env3|" : "env2|") + to_json_string(J::make_array({
        str(r.campus),str(course.course_id),str(r.reversed?"reverse":"forward"),num(r.laps),str(rain?"rain":"day"),
        str(modes.at(traffic)),traffic ? str(seed) : J{},J::make_bool(true),J{}}));
}

// Existing tickets carry numeric caps or an unlimited class identifier.
J encode_budget(BudgetClass group) {
    const int limit=budget_class_limit(group);
    return limit<0 ? str(budget_class_name(group)) : num(limit);
}

struct ChallengeBudget {
    BudgetClass group;
    double limit;

    // The original ticket format coupled permission to the "party" identifier.
    // Keep this rule local to tickets so ordinary price caps never imply a ban.
    bool allows_entertainment() const { return group == BudgetClass::Party; }

    std::string label() const {
        if (limit>=0) return to_json_string(num(limit))+" 元";
        return allows_entertainment() ? "不限预算（允许娱乐配件）" : "不限预算";
    }
};

ChallengeBudget decode_budget(const J& value) {
    if (value.is_string()) {
        const auto& name=value.as_string();
        require(name=="open" || name=="party","不支持此挑战档案");
        return {parse_budget_class(name),-1};
    }
    const double limit=value.as_number();
    require(limit>0 && limit<=9007199254740991. && std::floor(limit)==limit,"预算必须为正整数元");
    return {limit==400 ? BudgetClass::Cap400 : limit==700 ? BudgetClass::Cap700 : BudgetClass::Open,limit};
}

struct Verified {
    ResolvedRoute course;
    VehicleId vehicle;
    ChallengeBudget budget;
    bool rain;
    int traffic;
};

Verified verify(J& c, const BudgetContext& ctx, bool create=false) {
    check_challenge(c);
    text(c,"challengeId");
    auto revision = text(c,"mapRevision");
    auto vehicle = text(c,"vehicle");
    require(vehicle=="bike" || vehicle=="trail","暂不支持挑战单中的车型");
    const auto budget=decode_budget(c.at("budgetLimit"));
    auto ref = c.at("routeRef");
    if (ref.is_string()) ref = RouteStore::parse_route_ref(ref.as_string(),revision);
    if (!ref.has("mapRevision")) ref.set("mapRevision",str(revision));
    require(text(ref,"mapRevision")==revision, "挑战与路线的地图版本不符");
    auto course = RouteStore::resolve_route_ref(ref,ctx.world,ctx.courses);
    if (ref.has("layout")) require(text(ref,"layout")==course.layout, "路线与计时门不符");
    if (!create) require(text(c,"layout")==course.layout,"赛道布局与挑战单不符");
    ref.set("layout",str(course.layout));
    c.set("routeRef",ref);
    c.set("layout",str(course.layout));
    if (create) c.set("environmentKey",str(environment(course,ctx.rain,ctx.traffic)));
    const auto key = text(c,"environmentKey");
    for (bool rain : {false,true}) for (int tier = 0; tier<4; ++tier)
        if (key == environment(course,rain,tier)) return {std::move(course),parse_vehicle_id(vehicle),budget,rain,tier};
    throw Rejected("无法还原挑战单上的天气、车流或碰撞设置");
}

int cost(VehicleId vehicle, const BikeParts& parts, ChallengeBudget rule,const DrivingTuning& tuning) {
    require(sanitize_parts(vehicle,parts)==parts, "有配件不属于这辆车");
    if(tuning.assembly) {
        const auto kit=resolve_assembly(*tuning.assembly);
        require(kit.rideable && kit.parts==parts && tuning.assembly->vehicle==vehicle && valid_assembly(*tuning.assembly),
                "请检查装车清单");
    }
    const auto budget = build_cost(vehicle,parts,rule.group,tuning);
    require(!budget.illegal || rule.allows_entertainment(), "请在车库换下娱乐配件");
    require(rule.limit<0 || budget.total_price<=rule.limit, "已超预算，请在车库调整配装");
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
    snapshot.set("routeKey",str(RouteStore::route_key(c.at("routeRef"))));
    return snapshot;
}

int validate_result(const J& entry, const J& row) {
    format(row,"ChallengeResult");
    const auto& c=entry.at("challenge");
    check_challenge(c);
    const auto& snapshot=row.at("snapshot");
    require(text(snapshot,"gameVersion")==kChallengeGame && text(snapshot,"rulesRevision")==kChallengeRules,
            "成绩的游戏或规则版本不同，无法同榜");
    const auto expected=conditions(c);
    for (const auto& [key,value] : expected.as_object())
        require(same(snapshot.at(key),value),"成绩与挑战条件不符");
    text(snapshot,"attemptId"); text(snapshot,"participantId");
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
    return cost(vehicle,decode_parts(vehicle,snapshot.at("parts")),decode_budget(c.at("budgetLimit")),tuning);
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
    AtomicFile file(path);
    file.stream() << to_json_string(data) << '\n';
    require(file.commit(),"无法写入文件，请检查存储空间");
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
    return vehicle_name(parse_vehicle_id(text(c,"vehicle"))) + "  " + decode_budget(c.at("budgetLimit")).label()
        + "  " + (entry.at("rain").as_bool()?"雨天":"晴天") + "  " + traffic_labels.at(static_cast<size_t>(traffic));
}

std::string course_conditions(const J& entry) {
    const auto& c=entry.at("challenge");
    const auto& ref=c.at("routeRef");
    std::string label=text(ref,"campus");
    if(const auto* variant=ref.find("variant");variant && variant->is_object()) {
        label+=variant->string_or("direction","")=="reverse"?"    反向":"    正向";
        if(const auto* laps=variant->find("laps");laps && laps->is_number()) label+="    "+to_json_string(*laps)+" 圈";
    }
    return label+"    单号 "+text(c,"challengeId").substr(0,8);
}

struct Rank { const J* row; double time; int total; };
std::vector<Rank> standings(const J& entry) {
    std::vector<Rank> ranks;
    for (const auto& row : entry.at("results").as_array()) {
        try {
            ranks.push_back({&row,row.at("timeMs").as_number(),validate_result(entry,row)});
        } catch (const std::exception&) { continue; }
    }
    std::stable_sort(ranks.begin(),ranks.end(),[](auto a,auto b){return a.time<b.time;});
    return ranks;
}

const J* personal_best(const std::vector<Rank>& ranks,const std::string& participant) {
    for (const auto& rank:ranks)
        if (text(rank.row->at("snapshot"),"participantId")==participant) return rank.row;
    return nullptr;
}

std::string race_gap(double ms,bool cumulative) {
    const auto ticks=std::llround(ms);
    if (!ticks) return cumulative?"累计持平":"本段持平";
    const auto prefix=cumulative?(ticks<0?"累计领先 ":"累计落后 "):(ticks<0?"快 ":"慢 ");
    std::ostringstream out;
    out<<prefix<<std::fixed<<std::setprecision(3)<<std::abs(ticks)/1000.<<" 秒";
    return out.str();
}

// Both rows have been validated against this ticket. All gaps are from
// the local rider's perspective, with no reconstruction of either ride.
JourneyPage split_page(const J& entry,const J& best,const J& other,const std::string& participant) {
    const auto& a=best.at("splitsMs").as_array();
    const auto& b=other.at("splitsMs").as_array();
    const bool zero=a.front().as_number()==0;
    require(zero==(b.front().as_number()==0),"两次起点计时方式不同，无法逐门对照");
    const auto rider=text(other.at("snapshot"),"participantId");
    JourneyPage p{"逐门对照",text(entry,"name"),
        "本单我的最佳  "+minutes(best.at("timeMs").as_number())+"\n"+
        (rider==participant?"我的另一次":rider.substr(0,8))+"  "+minutes(other.at("timeMs").as_number())+
        "\n快慢以我为准。点区间看双方用时。"};
    double prev_a=0,prev_b=0;
    int previous_leader=0;
    for (size_t i=zero?1:0;i<a.size();++i) {
        const double x=a[i].as_number(),y=b[i].as_number();
        const auto gate=i+(zero?0:1);
        const auto from=gate==1?"起步":std::to_string(gate-1)+" 门";
        const auto to=i+1==a.size()?"终点":std::to_string(gate)+" 门";
        const auto gap=std::llround(x-y);
        const int leader=(gap<0)-(gap>0);
        auto detail=race_gap(x-y,true);
        if (leader*previous_leader<0) detail+=leader>0?"    我反超":"    被反超";
        if (leader) previous_leader=leader;
        p.rows.push_back({from+" → "+to+"    "+race_gap((x-prev_a)-(y-prev_b),false),
            detail,"split:"+std::to_string(i),true,
            "本段  我 "+minutes(x-prev_a)+"    对照 "+minutes(y-prev_b)+"\n"+
            "累计  我 "+minutes(x)+"    对照 "+minutes(y)});
        prev_a=x;
        prev_b=y;
    }
    p.rows.push_back({"返回榜单",{},"back"});
    return p;
}

std::optional<BudgetComparison> leaderboard(JourneyPage& page,const J& entry,const BudgetContext& ctx,
                                            const std::string& compare,const std::string& participant) {
    std::optional<BudgetComparison> comparison;
    const auto ranks=standings(entry);
    const auto rejected=entry.at("results").as_array().size()-ranks.size();
    const auto* best=personal_best(ranks,participant);
    size_t place=0;
    for (size_t i=0;i<ranks.size();++i) {
        const auto& rank=ranks[i];
        const auto& snapshot=rank.row->at("snapshot");
        const auto rider=text(snapshot,"participantId");
        if (!i || ranks[i-1].time!=rank.time) place=i+1;
        const auto id="compare:"+std::to_string(i);
        const auto name=rank.row==best?"我的最佳":rider==participant?"我":rider.substr(0,8);
        page.rows.push_back({"第 "+std::to_string(place)+" 名  "+minutes(rank.time),name+"  "+price(rank.total)+"    看配装",id});
        if (best && rank.row!=best)
            page.rows.push_back({"逐门对照",name+"  "+minutes(rank.time)+"  与我的最佳比较",
                                 "rank:"+std::to_string(i)});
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
    return leaderboard(page,*entry,ctx,compare_id_,participant_);
}

double BudgetChallenges::garage_limit() const {
    if (archive_.is_null() || read_only_) return -1;
    if (const auto* entry=find_entry(archive_,selected_id_))
        return decode_budget(entry->at("challenge").at("budgetLimit")).limit;
    return budget_class_limit(draft_budget_);
}

bool BudgetChallenges::allows_entertainment() const {
    if (archive_.is_null() || read_only_) return false;
    if (const auto* entry=find_entry(archive_,selected_id_))
        return decode_budget(entry->at("challenge").at("budgetLimit")).allows_entertainment();
    return false;
}

void BudgetChallenges::load(const std::string& save_root) {
    *this = {};
    directory_=fs::path(save_root)/"challenges";
    archive_=envelope("BudgetChallengeArchive");
    archive_.set("entries",J::make_array());
    try {
        fs::create_directories(directory_/"inbox");
        const auto path=directory_/kChallengeFile;
        if (fs::exists(path)) {
            auto saved=parse_json_file(path.string());
            format(saved,"BudgetChallengeArchive");
            participant_=text(saved,"participantId");
            for (const auto& entry : saved.at("entries").as_array()) {
                const auto& c=entry.at("challenge");
                check_challenge(c);
                text(c,"challengeId"); text(c.at("routeRef"),"campus"); text(entry,"name");
                require(entry.at("gates").as_number()>=2 &&
                        entry.at("length").as_number()>0,"挑战档案不完整");
                conditions(c);
                summary(entry);
                entry.at("results").as_array();
            }
            selected_id_=saved.string_or("selectedId","");
            archive_=std::move(saved);
        } else {
            participant_=new_id();
            // V1 did not distinguish simulation rules. Only the local rider ID is portable.
            const auto old=directory_/"archive.json";
            if (fs::exists(old)) {
                notice_="旧挑战的规则无法核实，原档已保留。请新建或导入二代挑战单。";
                try {
                    const auto prior=parse_json_file(old.string());
                    const auto id=prior.string_or("participantId","");
                    if (prior.string_or("format","")=="BudgetChallengeArchive" &&
                        prior.number_or("schemaVersion",0)==1 && id.size()==32 &&
                        id.find_first_not_of("0123456789abcdef")==std::string::npos)
                        participant_=id;
                } catch (const std::exception&) {
                    // An unreadable old archive must not block new challenges.
                }
            }
        }
    } catch (const std::exception&) {
        notice_="无法读取挑战档案，已保留原文件。";
        read_only_=true;
    }
}

void BudgetChallenges::persist(J next) {
    require(!read_only_ && !directory_.empty(),"挑战档案不可写");
    next.set("participantId",str(participant_));
    write_file(directory_/kChallengeFile,next);
    archive_=std::move(next);
    selected_id_=archive_.string_or("selectedId","");
}

std::optional<BudgetDocument> BudgetChallenges::document(std::string_view kind) const {
    if(read_only_ || archive_.is_null()) return {};
    try {
        const auto* entry=find_entry(archive_,selected_id_);
        if(kind=="export" && entry)
            return BudgetDocument{entry->at("challenge"),"当前挑战单",
                text(*entry,"name")+"    "+summary(*entry)+"\n"+course_conditions(*entry),false};
        const J* result=nullptr;
        if(kind=="result") {
            result=archive_.find("lastResult");
            if(!result) return {};
            const auto& snapshot=result->at("snapshot");
            entry=find_entry(archive_,text(snapshot,"challengeId"));
            if(!entry || text(snapshot,"participantId")!=participant_) return {};
            validate_result(*entry,*result);
            const auto& results=entry->at("results").as_array();
            if(std::none_of(results.begin(),results.end(),[&](const J& r){return same(r,*result);})) return {};
        } else if(kind=="best" && entry) {
            for(const auto& r:entry->at("results").as_array()) {
                try {
                    if(text(r.at("snapshot"),"participantId")!=participant_) continue;
                    validate_result(*entry,r);
                    if(!result || r.at("timeMs").as_number()<result->at("timeMs").as_number()) result=&r;
                } catch(const std::exception&) { continue; }
            }
        }
        if(!result || !entry) return {};
        const bool current=text(entry->at("challenge"),"challengeId")==selected_id_;
        return BudgetDocument{*result,kind=="best"?"本单我的最佳":"所有挑战中我的最近完赛",
            text(*entry,"name")+"    "+minutes(result->at("timeMs").as_number())+(current?"    当前单":"    其他挑战单")+
            "\n"+course_conditions(*entry)+"\n骑手 "+participant_.substr(0,8)+"    "+summary(*entry),true};
    } catch(const std::exception&) { return {}; }
}

JourneyPage BudgetChallenges::page(const BudgetContext& ctx) const {
    JourneyPage p{"友人对战","离线自赛，与朋友交换挑战单和成绩",notice_};
    if (read_only_ || archive_.is_null()) return p;
    if (splits_) return *splits_;
    if(exchange_) {
        p.title="核对导出内容";
        p.subtitle=exchange_->title;
        if(!p.body.empty()) p.body+="\n";
        p.body+=exchange_->description+(exchange_->result?"\n包含骑手编号、配装和分段用时。":"\n只包含挑战条件，不附成绩。");
        p.rows.push_back({"另存文件","新建 JSON 文件，保留已有文件","save-document"});
        p.rows.push_back({"存入 outbox","在本档案的 challenges 文件夹中保存副本","outbox"});
        p.rows.push_back({"返回友人对战","不再导出","back"});
        return p;
    }
    if (!p.body.empty()) p.body+="\n";
    const auto* entry=find_entry(archive_,selected_id_);
    if (entry) {
        const auto& c=entry->at("challenge");
        const auto& ref=c.at("routeRef");
        auto v=parse_vehicle_id(text(c,"vehicle"));
        const auto rule=decode_budget(c.at("budgetLimit"));
        std::string reason;
        if (text(ref,"campus")!=ctx.world.campus()) reason="请先前往 "+text(ref,"campus");
        else if (v!=ctx.vehicle) reason="请在车库换成"+vehicle_name(v);
        else {
            try { cost(v,ctx.parts,rule,ctx.tuning); }
            catch (const Rejected& e) { reason=e.what(); }
        }
        p.subtitle=text(*entry,"name")+"    "+summary(*entry);
        p.body+=course_conditions(*entry);
        if (v==ctx.vehicle && rule.limit>=0) {
            const int total = build_cost(ctx.vehicle,ctx.parts,BudgetClass::Open,ctx.tuning).total_price;
            p.body+="\n当前配装 "+price(total);
            double left=rule.limit-total;
            p.body+=(left>=0 ? "    还可用 " : "    超预算 ")+to_json_string(num(std::abs(left)))+" 元";
        }
        if (!reason.empty()) p.body+="    "+reason;
        p.rows.push_back({"开始挑战",reason.empty()?"单独排名，完整完赛后可导出成绩":reason,"begin",reason.empty()});
        if (!rule.allows_entertainment()) p.body+="\n本单禁用娱乐配件。";
    } else p.body+="先选好赛道和车型，在车库调整配件，再创建挑战单。";
    p.rows.push_back({"进入车库",entry?"调整实车配装，返回后继续这张挑战单":"选择车型与配装，返回后创建新单","garage"});
    p.rows.push_back({"选择路线",ctx.selected ? ctx.selected->name : "在赛事中心选好方向与圈数","route"});
    const ChallengeBudget draft{draft_budget_,double(budget_class_limit(draft_budget_))};
    const auto label=draft.label();
    p.rows.push_back({"新挑战预算",label+"    新建挑战单禁用娱乐配件","limit"});
    const bool can_issue=ctx.selected && !ctx.selected->route_code.empty();
    p.rows.push_back({"创建挑战单",can_issue?vehicle_name(ctx.vehicle)+"    "+label+
        (ctx.selected->reversed?"    反向":"    正向")+"    "+std::to_string(ctx.selected->laps)+" 圈"+
        (ctx.rain?"    雨天":"    晴天")+"    "+traffic_labels.at(ctx.traffic):"请另选带路线码的赛道","issue",can_issue});
    p.rows.push_back({"选择挑战或成绩文件","导入一份 JSON 文件，先导入挑战单再导入成绩","open-document"});
    p.rows.push_back({"从 inbox 导入","读取本档案 challenges 文件夹下的 inbox","import"});
    for(auto kind:{"export","best","result"}) {
        if(auto d=document(kind)) p.rows.push_back({"导出"+d->title,d->description.substr(0,d->description.find('\n')),
                                                     std::string("review:")+kind});
    }
    if (entry) leaderboard(p,*entry,ctx,compare_id_,participant_);
    for (const auto& saved : archive_.at("entries").as_array()) {
        const auto id=text(saved.at("challenge"),"challengeId");
        p.rows.push_back({(id==selected_id_?"已选  ":"")+text(saved,"name"),summary(saved)+"    "+id.substr(0,8),"pick:"+id});
    }
    return p;
}

bool career_route_available(const std::string& code,const std::string& campus,const std::string& revision) {
    return RouteStore::route_available(code,campus,revision);
}

std::optional<CustomRoute> resolve_career_route(const std::string& code,MapWorldQuery& world,
                                                const std::vector<OfficialCourse>& courses,std::string* layout) {
    auto result=RouteStore::resolve_route_code(code,world,courses);
    if (!result) return std::nullopt;
    if (layout) *layout=std::move(result->layout);
    return std::move(result->route);
}

std::optional<BudgetLaunch> BudgetChallenges::select(const std::string& id,const BudgetContext& ctx,
                                                     const fs::path& selected_file) {
    if (read_only_ || archive_.is_null()) return {};
    notice_.clear();
    if (id=="back") { back(); return {}; }
    splits_.reset();
    try {
        if (id.starts_with("rank:")) {
            const auto* entry=find_entry(archive_,selected_id_);
            require(entry,"请先选择挑战单");
            const auto ranks=standings(*entry);
            const auto* best=personal_best(ranks,participant_);
            for (size_t i=0;best && i<ranks.size();++i) {
                if (id!="rank:"+std::to_string(i) || best==ranks[i].row) continue;
                splits_=split_page(*entry,*best,*ranks[i].row,participant_);
                return {};
            }
            throw Rejected("缺少本单可对照的成绩");
        }
        compare_id_.clear();
        if (id.starts_with("review:")) {
            exchange_=document(id.substr(7));
            require(bool(exchange_),"找不到可导出的有效记录");
        } else if (id=="limit") draft_budget_=cycle_budget_class(draft_budget_,1);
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
                auto ref=RouteStore::parse_route_ref(route.route_code,route.map_revision);
                ref.set("variant",J::make_object({{"direction",str(route.reversed?"reverse":"forward")},{"laps",num(route.laps)}}));
                c.set("challengeId",str(new_id()));
                c.set("routeRef",ref);
                c.set("mapRevision",str(route.map_revision));
                c.set("vehicle",str(vehicle_id_name(ctx.vehicle)));
                c.set("budgetLimit",encode_budget(draft_budget_));
                c.set("rulesRevision",str(kChallengeRules));
                merge(std::move(c),true);
            } else {
                std::vector<J> files;
                auto read=[&](const fs::path& path) {
                    require(fs::is_regular_file(fs::symlink_status(path)) && fs::file_size(path)<=1024*1024,"挑战文件不可读或超过 1 MB");
                    std::ifstream input(path,std::ios::binary);
                    require(bool(input),"无法读取所选文件");
                    files.push_back(parse_json(std::string(std::istreambuf_iterator<char>(input),{})));
                };
                if(!selected_file.empty()) read(selected_file);
                else for (const auto& file : fs::directory_iterator(directory_/"inbox"))
                    if (file.is_regular_file() && file.path().extension()==".json") read(file.path());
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
        } else if (id=="outbox" || id=="result" || id=="export" || id=="best") {
            const auto source=id=="outbox"?exchange_:document(id);
            require(bool(source),"找不到可导出的记录");
            std::string name=source->result?"FORZERO-ChallengeResult":"FORZERO-BudgetChallenge";
            if(fs::exists(directory_/"outbox"/(name+".json"))) name+="-"+new_id().substr(0,12);
            write_file(directory_/"outbox"/(name+".json"),source->data);
            notice_="已导出到 outbox 文件夹  "+name+".json";
            exchange_.reset();
        } else if (id=="begin") {
            require(!active(),"请先结束当前挑战");
            const auto* entry=find_entry(archive_,selected_id_);
            require(entry,"请先选择挑战单");
            auto c=entry->at("challenge");
            auto verified=verify(c,ctx);
            require(ctx.vehicle==verified.vehicle,"请在车库选择"+vehicle_name(verified.vehicle));
            cost(ctx.vehicle,ctx.parts,verified.budget,ctx.tuning);
            course_id_=verified.course.course_id;
            traffic_suffix_=verified.course.traffic_suffix;
            running_id_=selected_id_;
            verified.course.route.name=text(*entry,"name");
            launch_=BudgetLaunch{std::move(verified.course.route),ctx.vehicle,ctx.parts,verified.rain,verified.traffic,verified.budget.group,ctx.tuning};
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
        snapshot.set("gameVersion",str(kChallengeGame));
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
