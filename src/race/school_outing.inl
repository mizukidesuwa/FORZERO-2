// The outing exists whether or not the player opens the phone.
// Only the work knows who waits, which stops they visit, and how they react.
namespace {
constexpr career::Stop evening[]{{"sports",1030,1045},{"canteen",1080,1110}};
constexpr auto& start=evening[0];
constexpr auto& dinner=evening[1];
constexpr string_view friend_name="球友大齐";
}

career::Itinerary Day::outing() const {
    if (!outing_today()) return {};
    return {std::span{evening}.subspan(cal.rain?1:0)};
}

bool Day::waiting_for_me() const {
    const auto* invite=letter("ride-invite");
    return invite && invite->status==Phase::Accepted && invite->outcome==Outcome::None &&
           minute<dinner.until;
}

void Day::schedule_outing() {
    if (!weekly) return;
    if (day>0 && (last(done,"ride-met")==day-1 || last(skipped,"ride-missed")==day-1))
        post("ride-yesterday",540);
    if (!outing_today()) return;
    // Restore the plan from the existing journal. Delivered posts are never regenerated.
    if (last(done,"ride-dinner")==day) timeline.apply({{"qi","met"}});
    else if (last(done,"ride-met")==day) timeline.apply({{"qi","met-start"}});
    else if (letter("ride-withdraw")) timeline.apply({{"qi","cancelled"}});
    else if (reply("ride-invite")=="go") timeline.apply({{"qi","coming"}});
    const int cutoff=cal.rain?dinner.from:start.until;
    post("ride-invite",1000,cutoff);
    if (!cal.rain) {
        timeline.schedule({"ride-wait",double(start.from)},{{"qi","coming"}});
        timeline.schedule({"ride-left",double(start.until)},{{"qi","coming"}});
    }
    timeline.schedule({"ride-food",double(dinner.from)},{{"qi","coming"}});
    timeline.schedule({"ride-return",double(dinner.from)},{{"qi","met-start"}});
    timeline.schedule({"ride-gone",double(dinner.until)},{{"qi","coming"}});
}

void Day::update_outing() {
    if (last(done,"ride-dinner")==day && !ledger.purchases.empty()) {
        const auto& order=ledger.purchases.back();
        if (order.venue_id=="zhiyuan-canteen" && order.minute>=met_at_table && order.minute<dinner.until)
            done["ride-meal"]=day;
    }
    if (minute<dinner.until) return;
    if (task=="outing") task.clear();
    if (reply("ride-invite")=="go" && timeline.finish("ride-invite",Outcome::Failed))
        skipped["ride-missed"]=day;
}

bool Day::plan_outing(const string& option) {
    const bool declines=option=="no";
    if (!timeline.respond("ride-invite",option,declines) || declines) return false;
    timeline.apply({{"qi","coming"}});
    if (task.empty() && !delivering && event.empty() && !quiet_route) {
        depart("outing");
        return true;
    }
    return false;
}

bool Day::withdraw() {
    if (!waiting_for_me() || !timeline.finish("ride-invite",Outcome::Cancelled)) return false;
    timeline.apply({{"qi","cancelled"}});
    post("ride-withdraw",minute);
    if (task=="outing") task.clear();
    return true;
}

bool Day::can_find_friend() const {
    const auto* stop=outing().next(minute);
    return stop && letter("ride-invite") && last(done,stop==&dinner?"ride-dinner":"ride-met")!=day;
}

bool Day::can_greet() const {
    const auto* stop=outing().present(minute);
    return stop && !aboard && can_find_friend() &&
           friend_stop.target==stop->place &&
           friend_stop.held>=.65 && range(stop->place)<=10;
}

bool Day::greet() {
    if (!can_greet()) return false;
    const bool at_dinner=minute>=dinner.from;
    if (at_dinner) { done["ride-dinner"]=day; met_at_table=minute; }
    else done["ride-start"]=day;
    done["ride-met"]=day;
    timeline.apply({{"qi",at_dinner?"met":"met-start"}});
    // Meeting by chance after calling off an appointment is a separate fact.
    timeline.finish("ride-invite",Outcome::Completed);
    if (task=="outing") task.clear();
    scene=at_dinner?"ride-table":"ride-start";
    return true;
}

string Day::outing_hint() const {
    const auto* next=outing().next(minute);
    if (!next) return {};
    const bool first=next->place==start.place;
    const string where=first?"体育场":"智苑食堂";
    if (minute<next->from)
        return where+"　"+clock(next->from)+" 碰头";
    return where+"　大齐在这儿，到 "+clock(next->until);
}

string Day::outing_summary() const {
    if (last(done,"ride-meal")==day) return "\n跟大齐在智苑食堂吃了晚饭。";
    if (last(done,"ride-start")==day && last(done,"ride-dinner")==day) return "\n在体育场见了大齐，晚饭时又碰上了。";
    if (last(done,"ride-dinner")==day) return "\n在智苑食堂遇到了大齐。";
    if (last(done,"ride-met")==day) return "\n在体育场跟大齐碰了头。";
    if (last(skipped,"ride-missed")==day) return "\n答应了大齐，最后没碰上。";
    return {};
}

Message Day::outing_message(const Letter& row) const {
    Message m;
    m.title=friend_name;
    const auto& id=row.id;
    if (id=="ride-invite") {
        m.body=cal.rain?"下雨了，今天不骑了。六点智苑食堂一起吃饭？":
            day%7==5?"今天睡到中午，想出去透透气。五点十分体育场见？五点二十五出发，六点智苑吃饭。":
            day%7==3?"刚把车收拾好，五点十分去体育场试试车。五点二十五走，六点去智苑，要来吗？":
            "五点十分在体育场碰头，绕湖骑一圈？我等到五点二十五。六点去智苑食堂。";
        m.option("go",cal.rain?"好，六点见":"来，等我一下");
        m.option("no","今天先不约了");
        if (row.reply=="no") m.follow="行，那我自己去。";
        if (row.reply=="go") m.follow=cal.rain?"好，我先去占位置。":"好。没赶上就直接来吃饭。";
    } else if (id=="ride-wait") m.body="到了。靠跑道这边，穿灰衣服的。";
    else if (id=="ride-left") m.body="我先出发啦。别追了，六点食堂见。";
    else if (id=="ride-food") m.body="智苑一楼，靠门第二张桌。六点半我得走。";
    else if (id=="ride-return") m.body="我到智苑了。靠门第二桌，给你留了个位置，六点半走。";
    else if (id=="ride-gone") m.body="我走啦，今天没碰上。";
    else if (id=="ride-withdraw") {
        m.mine=true;
        m.body="今天赶不上了，你别等我。";
        m.follow="好，知道啦。回头约。";
    } else if (id=="ride-yesterday") {
        if (last(done,"ride-meal")==day-1) m.body="昨天咱俩坐的位置风好大，我那碗面没两分钟就凉了。";
        else if (last(done,"ride-dinner")==day-1) m.body="昨天在食堂忘跟你说了，你要借打气筒的话，我宿舍有。";
        else if (last(done,"ride-met")==day-1) m.body="昨天体育场有人拍晚霞，咱俩的车刚好在照片角上。";
        else m.body="昨天等了你一会儿。下次赶不上跟我说一声啊。";
    }
    return m;
}
