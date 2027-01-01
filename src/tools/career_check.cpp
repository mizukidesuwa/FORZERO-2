#include "race/career.hpp"
#include "race/route_store.hpp"
#include "race/tuning_io.hpp"
#include "race/workshop_network.hpp"

#include <chrono>
#include <fstream>
#include <iostream>

namespace {
using namespace forzero;
namespace fs=std::filesystem;
using J=JsonValue;
void check(bool ok,const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
void put(const fs::path& path,const J& value) {
    std::ofstream output(path,std::ios::binary);
    output << to_json_string(value);
    check(bool(output),"cannot stage input");
}
RunRecord result(const BudgetLaunch& start) {
    RunRecord run;
    run.campus=start.route.campus;
    run.route_id=start.route.id;
    run.parts=start.parts;
    if (start.tuning) run.tuning=*start.tuning;
    run.vehicle=start.vehicle;
    run.budget_class=budget_class_name(start.budget);
    run.weather=start.rain?"rain":"day";
    for (size_t i=0;i<start.route.gates.size();++i) run.splits_ms.push_back(500.25+i*4231.125);
    run.time_ms=run.splits_ms.back();
    return run;
}
void exercise(const fs::path& root) {
    const std::string london="assets/maps/bloomsbury/";
    MapWorldQuery world(london+"world.fzwq");
    auto courses=load_official_courses(world,london+"official.json");
    auto designed=load_designed_courses(world,london+"designed.json");
    courses.insert(courses.end(),designed.begin(),designed.end());
    int count=0;
    for (const auto& c:courses) {
        ++count;
        const auto& code=c.route.route_code;
        const auto resolved=RouteStore::resolve_route_code(code,world,courses);
        check(RouteStore::route_available(code,world.campus(),world.map_revision()) &&
              resolved.has_value() && !resolved->layout.empty() &&
              career_route_available(code,world.campus(),world.map_revision()) &&
              resolve_career_route(code,world,courses).has_value(),"missing "+code);
    }
    for (const auto& campus:{"whut","yuehai","gdut","shunde","shunde2","tai-tam-tuk","zzu"}) {
        auto path=std::string("assets/maps/")+campus+"/";
        MapWorldQuery map(path+"world.fzwq");
        auto catalog=load_official_courses(map,path+"official.json");
        if (fs::exists(path+"designed.json")) {
            auto local=load_designed_courses(map,path+"designed.json");
            catalog.insert(catalog.end(),local.begin(),local.end());
        }
        for (const auto& c:catalog) {
            const auto& code=c.route.route_code;
            const auto resolved=RouteStore::resolve_route_code(code,map,catalog);
            check(RouteStore::route_available(code,campus,map.map_revision()) &&
                  resolved.has_value() && !resolved->layout.empty() &&
                  career_route_available(code,campus,map.map_revision()) &&
                  resolve_career_route(code,map,catalog).has_value(),"missing "+code);
            ++count;
        }
    }
    check(count==178,"challenge catalog variant count");
    check(!RouteStore::route_available(courses.front().route.route_code,"whut",world.map_revision()) &&
          !career_route_available(courses.front().route.route_code,"whut",world.map_revision()),"wrong map");
    BudgetContext ctx{world,courses,&courses.front().route,VehicleId::Bike,{},true,2};
    BudgetChallenges session;
    auto dir=root/"challenges";
    const auto archive=dir/"archive-v2.json";
    fs::create_directories(dir);
    const auto old=dir/"archive.json";
    const std::string rider="1234567890abcdef1234567890abcdef";
    const auto legacy=J::make_object({{"format",J::make_string("BudgetChallengeArchive")},
        {"schemaVersion",J::make_number(1)},{"participantId",J::make_string(rider)},
        {"entries",J::make_array({J::make_string("previous leaderboard")})}});
    put(old,legacy);
    session.load(root.string());
    check(!fs::exists(archive) && session.page(ctx).body.find("原档已保留")!=std::string::npos,
          "legacy archive silently reinterpreted");
    session.select("issue",ctx);
    check(fs::exists(archive),session.page(ctx).body);
    session.select("export",ctx);
    auto issued=parse_json_file((dir/"outbox/FORZERO-BudgetChallenge.json").string());
    check(issued.number_or("schemaVersion",0)==2 && issued.string_or("rulesRevision","")=="forzero-2-competition-v1" &&
          parse_json_file(archive.string()).string_or("participantId","")==rider,"wrong generation or lost participant");
    check(!issued.at("challengeId").as_string().empty(),"missing challenge id");
    ctx.rain=false; ctx.traffic=0;
    ctx.parts.tyres="glue";
    check(!session.select("begin",ctx),"illegal equipment");
    ctx.parts.tyres="race"; ctx.parts.frame="agile";
    check(!session.select("begin",ctx),"over budget");
    ctx.parts={}; ctx.parts.gears="long";
    const auto launch=session.select("begin",ctx);
    check(launch && launch->rain && launch->traffic==2 && launch->budget==BudgetClass::Cap400,session.page(ctx).body);
    auto run=result(*launch);
    run.splits_ms.pop_back();
    session.finish(run);
    check(!parse_json_file(archive.string()).has("lastResult"),"incomplete splits");
    check(session.activate_retry(),"retry");
    run=result(*launch);
    session.finish(run);
    check(!session.active() && parse_json_file(archive.string()).has("lastResult"),session.page(ctx).body);
    const auto saved=to_json_string(parse_json_file(archive.string()));
    session.finish(run);
    check(to_json_string(parse_json_file(archive.string()))==saved,"double finish");
    session.select("result",ctx);
    auto record=parse_json_file((dir/"outbox/FORZERO-ChallengeResult.json").string());
    session.cancel();
    session.select("review:best",ctx);
    check(session.exchange() && to_json_string(session.exchange()->data)==to_json_string(record),"personal best source");
    session.back();
    {
        const auto copy=root/"review";
        fs::create_directories(copy/"challenges");
        fs::copy_file(archive,copy/"challenges/archive-v2.json");
        BudgetChallenges review;
        review.load(copy.string());
        review.select("issue",ctx);
        review.select("review:best",ctx);
        check(!review.exchange(),"no result for fresh ticket");
        review.select("review:result",ctx);
        check(review.exchange() && review.exchange()->description.find("其他挑战单")!=std::string::npos &&
              to_json_string(review.exchange()->data)==to_json_string(record),"latest result from other ticket");
        const auto prior=copy/"challenges/outbox/FORZERO-ChallengeResult.json";
        fs::create_directories(prior.parent_path());
        put(prior,issued);
        review.select("outbox",ctx);
        check(to_json_string(parse_json_file(prior.string()))==to_json_string(issued),"previous export preserved");
    }
    check(!session.activate_retry(),"late retry");
    {
        const auto copy=root/"gate_review";
        fs::create_directories(copy/"challenges");
        const auto file=copy/"challenges/archive-v2.json";
        fs::copy_file(archive,file);
        BudgetChallenges review;
        review.load(copy.string());
        auto has_comparison=[&] {
            const auto page=review.page(ctx);
            return std::any_of(page.rows.begin(),page.rows.end(),[](const auto& r){return r.id.starts_with("rank:");});
        };
        check(!has_comparison(),"compared own best with itself");
        auto other=record;
        auto snapshot=other.at("snapshot");
        snapshot.set("participantId",J::make_string("other-rider"));
        other.set("snapshot",snapshot);
        auto times=other.at("splitsMs");
        for (size_t i=0;i<times.arr_val.size();++i)
            times.arr_val[i]=J::make_number(run.splits_ms[i]+(i==0?3000:i==1?1000:-1000));
        other.set("splitsMs",times);
        other.set("timeMs",times.arr_val.back());
        put(copy/"peer.json",other);
        review.select("import",ctx,copy/"peer.json");
        check(has_comparison(),"missing comparison after import");
        const bool overtaken=times.arr_val.size()>2;
        const auto before=to_json_string(parse_json_file(file.string()));
        review.select(overtaken?"rank:0":"rank:1",ctx);
        const auto page=review.page(ctx);
        check(page.title=="逐门对照" && page.rows.size()==times.arr_val.size()+1 &&
              page.rows[0].title.ends_with("快 3.000 秒") && page.rows[1].title.ends_with("慢 2.000 秒") &&
              page.rows[1].detail=="累计领先 1.000 秒" &&
              (!overtaken || page.rows[2].detail=="累计落后 1.000 秒    被反超"),"segment vs cumulative gap");
        check(review.back() && !review.back() && review.page(ctx).title=="友人对战" &&
              to_json_string(parse_json_file(file.string()))==before,"review changed archive or back stack");
        review.select("issue",ctx);
        check(!has_comparison(),"cross-ticket comparison");
        review.select("rank:0",ctx);
        check(review.page(ctx).title=="友人对战","stale comparison");
        std::cout<<"[PASS] offline comparison, "<<times.arr_val.size()<<" gates, +3/-2 seconds, one second ahead\n";
    }
    {
        const auto local=root/"unlimited", remote=root/"other";
        BudgetChallenges host,guest;
        host.load(local.string());
        guest.load(remote.string());
        auto bike=ctx;
        bike.parts.tyres="race";
        bike.parts.frame="aero";
        host.select("limit",bike);
        host.select("issue",bike);
        check(host.garage_limit()==700 && !host.allows_entertainment(),"garage did not use ticket cap");
        check(!host.select("begin",bike),"860 yuan admitted to 700");
        host.select("limit",bike);
        for (auto group:{BudgetClass::Open,BudgetClass::Party}) {
            if (group==BudgetClass::Open) {
                host.select("issue",bike);
                host.select("limit",bike); // Editing the next ticket must not change this one.
            } else {
                // A previously issued unlimited ticket can still carry entertainment permission.
                auto ticket=issued;
                ticket.set("challengeId",J::make_string("11112222333344445555666677778888"));
                ticket.set("budgetLimit",J::make_string("party"));
                const auto file=local/"legacy.json";
                put(file,ticket);
                host.select("import",bike,file);
            }
            bike.parts.tyres="glue";
            check(host.garage_limit()<0 && host.allows_entertainment()==(group==BudgetClass::Party),
                  "garage confused unlimited price with equipment permission");
            if (group==BudgetClass::Open) {
                check(!host.select("begin",bike),"party tyres admitted to open");
                bike.parts.tyres="race";
            }
            auto race=host.select("begin",bike);
            check(race && race->budget==group,host.page(bike).body);
            host.finish(result(*race));
            host.cancel();
            host.select("review:export",bike);
            check(host.exchange() && host.exchange()->data.at("budgetLimit").as_string()==budget_class_name(group),
                  "ticket class lost");
            const auto file=remote/"input.json";
            put(file,host.exchange()->data);
            guest.select("import",bike,file);
            host.back();
            host.select("review:best",bike);
            check(host.exchange().has_value(),"missing unlimited result");
            auto row=host.exchange()->data;
            host.back();
            put(file,row);
            guest.select("import",bike,file);
            guest.load(remote.string());
            guest.select("compare:0",bike);
            auto rival=guest.comparison(bike);
            check(rival && rival->parts==bike.parts,"unlimited equipment lost on exchange");
            const auto page=guest.page(bike);
            check(page.subtitle.find(group==BudgetClass::Party?"允许娱乐配件":"不限预算")!=std::string::npos &&
                  page.body.find("超预算")==std::string::npos,"wrong unlimited summary");
            auto snapshot=row.at("snapshot");
            snapshot.set("attemptId",J::make_string("mismatch"));
            snapshot.set("budgetLimit",J::make_string(group==BudgetClass::Open?"party":"open"));
            row.set("snapshot",snapshot);
            put(file,row);
            guest.select("import",bike,file);
            check(guest.page(bike).body.find("成绩与挑战条件不符")!=std::string::npos,"mixed classes");
        }
        bike.parts={};
        host.select("issue",bike);
        auto race=host.select("begin",bike);
        check(race && race->budget==BudgetClass::Cap400,"open did not wrap to 400");
    }
    auto friend_root=root/"friend";
    auto inbox=friend_root/"challenges/inbox";
    auto peer_file=friend_root/"challenges/archive-v2.json";
    BudgetChallenges peer;
    peer.load(friend_root.string());
    put(inbox/"result.json",record);
    peer.select("import",ctx);
    check(!fs::exists(peer_file),"orphan result");
    put(inbox/"challenge.json",issued);
    peer.select("import",ctx);
    check(fs::exists(peer_file),peer.page(ctx).body);
    peer.select("import",ctx);
    auto rows=[&]{return parse_json_file(peer_file.string()).at("entries").arr_val.at(0).at("results").arr_val.size();};
    check(rows()==1,"duplicate");
    auto rejection=[&](J candidate) {
        put(inbox/"result.json",candidate);
        peer.select("import",ctx);
        check(rows()==1 && peer.page(ctx).body.find("已核对")==std::string::npos,"accepted malformed result");
    };
    auto copy=record;
    auto splits=copy.at("splitsMs");
    splits.arr_val[0]=splits.arr_val[1];
    copy.set("splitsMs",splits);
    rejection(copy);
    copy=record;
    auto snap=copy.at("snapshot");
    snap.set("attemptId",J::make_string("friend"));
    auto parts=snap.at("parts");
    parts.set("invalid",J::make_string("stock"));
    snap.set("parts",parts);
    copy.set("snapshot",snap);
    rejection(copy);
    copy=record;
    snap=copy.at("snapshot");
    snap.set("gameVersion",J::make_string("conflict"));
    copy.set("snapshot",snap);
    rejection(copy);
    snap.set("attemptId",J::make_string("friend"));
    copy.set("snapshot",snap);
    rejection(copy);
    copy=record;
    copy.set("schemaVersion",J::make_number(1));
    rejection(copy);
    copy=record;
    snap=copy.at("snapshot");
    snap.set("attemptId",J::make_string("friend"));
    snap.set("rulesRevision",J::make_string("ride-controls-v8"));
    copy.set("snapshot",snap);
    rejection(copy);
    snap.set("rulesRevision",issued.at("rulesRevision"));
    copy.set("snapshot",snap);
    put(inbox/"result.json",copy);
    peer.select("import",ctx);
    check(rows()==2,"different attempt");
    auto board=peer.page(ctx);
    check(std::count_if(board.rows.begin(),board.rows.end(),[](const auto& r){return r.title.starts_with("第 1 名");})==2,"shared place");
    check(std::none_of(board.rows.begin(),board.rows.end(),[](const auto& r){return r.id.starts_with("rank:");}),
          "two imported rows cannot stand in for a local best");
    for(bool old_schema : {false,true}) {
        auto incompatible=issued;
        incompatible.set("challengeId",J::make_string("other-id"));
        if(old_schema) incompatible.set("schemaVersion",J::make_number(1));
        else incompatible.set("rulesRevision",J::make_string("ride-controls-v8"));
        put(inbox/"challenge.json",incompatible);
        const auto before=to_json_string(parse_json_file(peer_file.string()));
        peer.select("import",ctx);
        check(to_json_string(parse_json_file(peer_file.string()))==before,"incompatible challenge imported");
    }
    {
        const auto backup=root/"mixed"/"challenges"/"archive-v2.json";
        fs::create_directories(backup.parent_path());
        auto mixed=parse_json_file(archive.string());
        auto entries=mixed.at("entries");
        auto& entry=entries.arr_val.at(0);
        auto results=entry.at("results");
        auto& bad=results.arr_val.at(0);
        auto foreign=bad.at("snapshot");
        foreign.set("gameVersion",J::make_string("other"));
        bad.set("snapshot",foreign);
        entry.set("results",results);
        mixed.set("entries",entries);
        mixed.set("lastResult",bad);
        put(backup,mixed);
        BudgetChallenges test;
        test.load((root/"mixed").string());
        const auto page=test.page(ctx);
        check(std::none_of(page.rows.begin(),page.rows.end(),[](const auto& r){return r.title.starts_with("第 ");}),
              "cached incompatible result ranked");
        test.select("review:result",ctx);
        check(!test.exchange(),"cached incompatible result exported");
        test.select("review:best",ctx);
        check(!test.exchange(),"cached incompatible personal best exported");
        auto challenge=entry.at("challenge");
        challenge.set("rulesRevision",J::make_string("other"));
        entry.set("challenge",challenge);
        mixed.set("entries",entries);
        put(backup,mixed);
        test.load((root/"mixed").string());
        test.select("issue",ctx);
        check(!test.select("begin",ctx) && to_json_string(parse_json_file(backup.string()))==to_json_string(mixed),
              "incompatible archive overwritten");
    }
    auto invalid=issued;
    invalid.set("layout",J::make_string("12345678"));
    put(inbox/"challenge.json",invalid);
    peer.select("import",ctx);
    check(peer.page(ctx).body.find("布局")!=std::string::npos,"wrong layout");
    session.load(root.string());
    check(session.select("begin",ctx).has_value(),"resume");
    session.cancel();
    session.select("limit",ctx);
    ctx.vehicle=VehicleId::Trail;
    ctx.parts={}; ctx.parts.brakes="soft"; ctx.parts.sprint="longDrive";
    auto graph=WorkshopNetwork(parse_json_file(london+"workshop.json"));
    auto layout=graph.build({"560.1,361.3","669.2,512.6"});
    auto route=layout.make_trial(world,"team-bedford","贝德福德短程");
    check(RouteStore::route_available(route.route_code,world.campus(),world.map_revision()) &&
          career_route_available(route.route_code,world.campus(),world.map_revision()),"network");
    auto reverse=layout.make_trial(world,"team-bedford","贝德福德反向",true);
    for (const auto* selected : {&route,&reverse,&designed.front().route}) {
        ctx.selected=selected;
        session.select("issue",ctx);
        auto race=session.select("begin",ctx);
        check(race && race->budget==BudgetClass::Cap700 && race->route.reversed==selected->reversed && race->route.route_code==selected->route_code,session.page(ctx).body);
        session.finish(result(*race));
        session.cancel();
    }
    {
        BudgetChallenges custom;
        custom.load((root/"custom").string());
        auto kit=trail::split({});
        kit.suspension[0]={-10,5};
        kit.suspension[1]={15,-20};
        for(auto& part:kit.items) {
            if(part.mount=="engine") part.key="torque";
            if(part.mount=="shock") part.key="stiff";
            if(part.mount=="rearTyre") part.key="mud";
        }
        kit.engaged=1;
        kit.items.push_back({"gear2","stock",27});
        ctx.tuning.assembly=kit;
        ctx.parts=project_assembly(ctx.tuning);
        custom.select("issue",ctx);
        check(!custom.select("begin",ctx),"405 bill admitted to 400");
        ctx.tuning.assembly->items.pop_back();
        auto race=custom.select("begin",ctx);
        check(race && race->tuning==ctx.tuning && race->parts==ctx.parts,"challenge discarded engine");
        auto run=result(*race);
        run.tuning={};
        custom.finish(run);
        const auto file=(root/"custom/challenges/archive-v2.json").string();
        check(!parse_json_file(file).has("lastResult") && custom.activate_retry(),"hardware changed during trial");
        custom.finish(result(*race));
        const auto saved=parse_json_file(file);
        check(read_tuning(saved.at("lastResult").at("snapshot"),ctx.vehicle)==ctx.tuning,"snapshot lost hardware");
        custom.cancel();
        ctx.tuning={};
        custom.load((root/"custom").string());
        custom.select("compare:0",ctx);
        auto other=custom.comparison(ctx);
        check(other && other->tuning==race->tuning && other->parts==race->parts,"comparison lost hardware");
        std::cout<<"[PASS] motorcycle budget challenge, frozen retry and leaderboard\n";
    }
    auto all=parse_json_file(archive.string());
    check(all.at("entries").arr_val.size()==4,"missing challenges");
    for (const auto& entry:all.at("entries").arr_val)
        check(entry.at("results").arr_val.size()==1,"missing results");
    check(to_json_string(parse_json_file(old.string()))==to_json_string(legacy),"legacy archive overwritten");
    std::cout<<"Verified 178 course variants, challenge admission, separate generations, file exchange, retries and tied ranks\n";
}
} // namespace

int main() {
    try {
        auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        exercise(std::filesystem::path("build/career-check")/std::to_string(stamp));
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Budget challenge check failed: " << e.what() << '\n';
        return 1;
    }
}
