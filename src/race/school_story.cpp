#include "race/story_day.hpp"

namespace forzero::school {
#include "race/school_outing.inl"
#include "race/school_ride.inl"
#include "race/school_dialogue.inl"

bool Day::answer(const string& id,const string& option) {
    agenda();
    const auto* row=letter(id);
    if (!row || !row->pending()) return false;
    const auto msg=describe(*this,*row);
    if (std::none_of(msg.options.begin(),msg.options.end(),[&](const auto& item){return item.first==option;})) return false;
    if (id=="ride-invite") return plan_outing(option);
    const bool no=option=="no" || option=="decline";
    auto e=find(roadside,id);
    if (e && (e->mode.empty()?box.id!=id:!available(*e))) return false;
    if (!timeline.respond(id,option,no)) return false;
    if (id=="seat" || find(talk,id)) return false;
    if (find(life,id)) {
        decisions[id]=day;
        if (option=="a") done[id]=day;
        return false;
    }
    if (e) {
        if (e->mode.empty()) { box.answered=true; box.at=elapsed; return false; }
        if (box.id==id) box.id.clear();
        if (no) { skipped[id]=day; return false; }
        depart();
        event=id;
        started=elapsed;
        via=over=boarded=false;
    } else if (id=="lunch") {
        if (no) scene="pass";
        else depart("food");
    } else if (id=="notice") {
        if (no) scene="leave";
        else if (cal.meeting=="online") { finish_meeting(); scene="online"; }
        else depart(msg.place);
    } else if (id=="library") depart(option=="mall"?"mall":option=="back"?"dorm":"library");
    return true;
}

// Preserve the existing diary labels at the file boundary.
static string status_label(const Letter& m) {
    switch (m.outcome) {
        case Outcome::Completed: return "已完成";
        case Outcome::Failed: return "未完成";
        case Outcome::Cancelled: return "已取消";
        default: break;
    }
    switch (m.status) {
        case Phase::Pending: return "待回复";
        case Phase::Accepted: return "已接受";
        case Phase::Declined: return "已拒绝";
        case Phase::Expired: return "已过期";
        default: return {};
    }
}
using Json=JsonValue;
namespace {
Json dates(const Dates& values) {
    Json obj=Json::make_object();
    for (auto& [id,value] : values) obj.set(id,Json::make_number(value));
    return obj;
}
int integer(const Json& value,int low,int high) {
    double n=value.as_number();
    if (!(n>=low && n<=high && std::floor(n)==n)) throw std::runtime_error("Invalid story index");
    return int(n);
}
}

Json Day::json() const {
    if (day<0) return {};
    auto n=Json::make_number;
    auto b=Json::make_bool;
    auto s=Json::make_string;
    Json letters=Json::make_array();
    for (auto& m : timeline.entries()) letters.arr_val.push_back(Json::make_object({
        {"id",s(m.id)},{"time",n(m.at)},{"expires",n(m.expires)},{"read",b(m.read)},
        {"status",s(status_label(m))},{"reply",s(m.reply)},{"phase",n(int(m.status))}
    }));
    return Json::make_object({
        {"metAtTable",n(met_at_table)},{"weekly",b(weekly)},{"day",n(day)},{"seed",n(seed)},{"done",dates(done)},{"skipped",dates(skipped)},
        {"history",dates(history)},{"decisions",dates(decisions)},{"purchases",ledger.json()},
        {"letters",letters},{"inbox",Json::make_object({{"id",s(box.id)},{"draw",n(box.draw)},
            {"at",n(box.at)},{"meters",n(box.meters)},{"next",n(box.next)},{"ready",n(box.ready)},
            {"answered",b(box.answered)}})},
        {"x",n(pos.x)},{"y",n(pos.y)},{"z",n(pos.z)},{"heading",n(heading)},
        {"minute",n(minute)},{"elapsed",n(elapsed)},{"started",n(started)},{"foodLeft",n(food_left)},
        {"busFrom",n(bus_from)},{"busTo",n(bus_to)},{"busElapsed",n(bus_elapsed)},
        {"delivering",b(delivering)},{"deferredFood",b(deferred_food)},{"quietRoute",b(quiet_route)},
        {"task",s(task)},{"event",s(event)},{"report",s(report)},{"scene",s(scene)},
        {"studyMinutes",n(studied)},{"late",b(late)},{"boarded",b(boarded)},{"over",b(over)},
        {"via",b(via)},{"played",b(played)},{"replay",b(replay)},{"visited",b(visiting)}
    });
}
void Day::load(const Json& j) {
    if (j.is_null()) return;
    auto num=[&](string_view key,double min=0,double max=1e10) {
        double x=j.at(key).as_number();
        if (!(x>=min && x<=max)) throw std::runtime_error("Invalid story value");
        return x;
    };
    weekly=j.bool_or("weekly",false);
    day=integer(j.at("day"),0,10000000);
    seed=uint32_t(num("seed",0,4294967295.));
    auto read=[&](Dates& values,string_view id) {
        for (auto& [key,data] : j.at(id).as_object()) values[key]=integer(data,0,day);
    };
    read(done,"done");
    read(skipped,"skipped");
    read(history,"history");
    read(decisions,"decisions");
    prepare();
    ledger.load(j.at("purchases"));
    for (auto& m : j.at("letters").as_array()) {
        Letter row{m.at("id").as_string(),m.at("time").as_number(),m.at("expires").as_number()};
        row.read=m.at("read").as_bool();
        row.reply=m.at("reply").as_string();
        const auto& label=m.at("status").as_string();
        if (label=="待回复") row.status=Phase::Pending;
        else if (label=="已接受") row.status=Phase::Accepted;
        else if (label=="已拒绝") row.status=Phase::Declined;
        else if (label=="已过期") row.status=Phase::Expired;
        else if (label=="已完成") row.outcome=Outcome::Completed;
        else if (label=="未完成") row.outcome=Outcome::Failed;
        else if (label=="已取消") row.outcome=Outcome::Cancelled;
        else if (!label.empty()) throw std::runtime_error("Unknown mail state");
        if (m.has("phase")) row.status=Phase(integer(m.at("phase"),0,int(Phase::Expired)));
        else if (row.outcome!=Outcome::None) {
            row.status=row.reply.empty()?Phase::Expired:row.reply=="no" || row.reply=="decline"?Phase::Declined:Phase::Accepted;
            if (row.id=="seat") row.outcome=Outcome::None;
            if (row.id=="notice" && cal.meeting=="cancel") {
                done["meeting-closed"]=day;
                row.outcome=Outcome::Cancelled;
            }
        } else if (row.id=="notice" && cal.meeting=="online" && row.reply=="join")
            row.outcome=Outcome::Completed;
        if (timeline.entries().size()>=96 || row.at>1411 || row.expires>1500 ||
            describe(*this,row).body.empty()) throw std::runtime_error("Invalid story mail");
        timeline.restore(std::move(row));
    }
    const auto& inbox=j.at("inbox");
    box={inbox.at("id").as_string(),integer(inbox.at("draw"),0,1000000000),
        inbox.at("at").as_number(),inbox.at("meters").as_number(),inbox.at("ready").as_number(),
        inbox.at("next").as_number(),inbox.at("answered").as_bool()};
    pos={num("x",-5000,5000),num("y",-500,500),num("z",-5000,5000)};
    heading=num("heading",-1e9,1e9);
    minute=num("minute",0,1411);
    if (j.has("metAtTable")) met_at_table=num("metAtTable",0,minute);
    elapsed=num("elapsed");
    started=num("started");
    food_left=num("foodLeft",0,10000);
    if (j.has("busFrom")) {
        bus_from=integer(j.at("busFrom"),-1,3);
        bus_to=integer(j.at("busTo"),-1,3);
        bus_elapsed=num("busElapsed",0,10000);
    }
    task=j.at("task").as_string();
    delivering=j.bool_or("delivering",task=="food");
    deferred_food=j.bool_or("deferredFood",false);
    quiet_route=j.bool_or("quietRoute",false);
    event=j.at("event").as_string();
    report=j.at("report").as_string();
    scene=j.at("scene").as_string();
    if ((!task.empty() && task!="food" && task!="lesson" && task!="outing" && !find(places,task)) ||
        (!event.empty() && (!mission() || mission()->mode.empty())) ||
        (!box.id.empty() && (!letter(box.id) || !find(roadside,box.id)))) throw std::runtime_error("Invalid story task");
    if (scene=="replay") scene="again";
    if (scene=="arcade") scene="game";
    studied=integer(j.at("studyMinutes"),0,240);
    late=j.at("late").as_bool();
    boarded=j.at("boarded").as_bool();
    over=j.at("over").as_bool();
    via=j.at("via").as_bool();
    played=j.at("played").as_bool();
    replay=j.at("replay").as_bool();
    visiting=j.at("visited").as_bool();
    agenda();
}
} // namespace forzero::school
