#include "race/story_economy.hpp"
#include "race/story_workshop.hpp"
#include "race/package_reader.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace forzero;
namespace money = story_economy;
using J = JsonValue;

void check(bool ok,const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
template<class F> void rejects(F f) {
    try { f(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Invalid story economy accepted");
}
const J book=parse_json(R"({
 "schemaVersion":3,
 "economy":{"initialBalance":500,"vehicles":{"bike":100,"trail":300},
    "parts":[{"vehicle":"bike","slot":1,"id":"short","price":140},
             {"vehicle":"trail","slot":1,"id":"climb","price":0}]},
 "chapters":[{"id":"a","nodes":[
    {"type":"choice","id":"intro","income":40,
     "options":[{"optionId":"join","fee":70,"income":10},{"optionId":"other","minBalance":600}],
     "notifications":[{"id":"mail","options":[{"optionId":"join","income":20}]}]},
    {"type":"choice","id":"again","options":[{"optionId":"join","income":35}]},
    {"type":"activity","id":"ride","branches":[{"fee":296,"income":300},{"income":200}]}]}]
})");
void validate_books() {
    money::validate(book);
    check(money::amount(J::make_number(1'000'000)) && !money::amount(J::make_number(1'000'001)),
          "Author price bound");
    for (const char* invalid:{
            R"({"initialBalance":1.5})",R"({"initialBalance":-1})",R"({"initialBalance":"5"})",
            R"({"initialBalance":0,"vehicles":{"car":5}})", R"({"initialBalance":1,"vehicles":{"bike":-1}})",
            R"({"initialBalance":1,"parts":[{"vehicle":"bike","slot":1,"id":"short","price":0}]})",
            R"({"initialBalance":1,"vehicles":{"bike":1},"parts":[{"vehicle":"bike","slot":5,"id":"short","price":10}]})",
            R"({"initialBalance":1,"vehicles":{"bike":1},"parts":[{"vehicle":"bike","slot":1,"id":"climb","price":10}]})",
            R"({"initialBalance":1,"vehicles":{"bike":1},"parts":[{"vehicle":"bike","slot":1,"id":"stock","price":10}]})"
    }) {
        auto bad=book;
        bad.set("economy",parse_json(invalid));
        rejects([&]{ money::validate(bad); });
    }
    const auto legacy=parse_json(R"({"schemaVersion":2})");
    J state=J::make_object();
    money::init(legacy,state);
    check(!money::enabled(legacy) && money::apply(legacy,state,J{}) && !state.has("economy"),"Legacy changed");
}
void play() {
    J state=J::make_object();
    money::init(book,state);
    const auto& nodes=book.at("chapters").arr_val[0].at("nodes").arr_val;
    const auto& options=nodes[0].at("options").arr_val;
    const auto& reply=nodes[0].at("notifications").arr_val[0].at("options").arr_val[0];
    const auto& branches=nodes[2].at("branches").arr_val;
    auto once=[&](const J& row,int cash) {
        for (int i=0;i<2;++i) {
            check(money::apply(book,state,row) && money::balance(state)==cash,"Duplicate or missing payment");
            state=parse_json(to_json_string(state));
            money::restore(book,state);
        }
    };
    auto command=[&](const std::string& id,int cash) {
        const auto p=money::page(book,state,false);
        check(std::any_of(p.rows.begin(),p.rows.end(),[&](const auto& r){return r.id==id && r.enabled;}),
              "Valid action not visible");
        check(money::choose(book,state,id) && money::balance(state)==cash,"Wrong purchase");
        check(!money::choose(book,state,id),"Stale click accepted");
        money::restore(book,state);
    };
    once(nodes[0],540);
    check(!money::apply(book,state,options[1]),"Bypassed minimum balance");
    once(options[0],480);
    once(reply,500);
    once(nodes[1].at("options").arr_val[0],535);
    check(!money::choose(book,state,"buy:bike:1:short"),"Bought part before vehicle");
    command("buy:bike",435);
    command("equip:bike",435);
    check(!money::choose(book,state,"equip:bike:1:short"),"Equipped unowned part");
    command("buy:bike:1:short",295);
    command("equip:bike:1:short",295);
    check(!money::apply(book,state,branches[0]) && !money::choose(book,state,"buy:trail") &&
          money::balance(state)==295,"Spent future income");
    once(branches[1],495);
    once(branches[0],499);
    command("buy:trail",199);
    command("equip:trail",199);
    command("buy:trail:1:climb",199);
    command("equip:trail:1:climb",199);
    check(money::equipped(state)->parts.gears=="climb","Wrong trail parts");
    command("equip:bike",199);
    check(money::equipped(state)->parts.gears=="short","Bike build lost");
    command("equip:bike:1:stock",199);
    check(money::equipped(state)->parts==BikeParts{},"Stock restore failed");
    check(money::page(book,state,true).rows.size()==10,"Wrong ledger length");

    for (int i=0;i<6;++i) {
        auto wallet=state.at("economy");
        auto ledger=wallet.at("ledger");
        if (i==0) wallet.set("balance",J::make_number(200));
        if (i==1) ledger.arr_val.front().set("income",J::make_number(41));
        if (i==2) ledger.arr_val.push_back(ledger.arr_val.back());
        if (i==3) ledger.arr_val[1].set("key",J::make_string("choice:other:join"));
        if (i==4) wallet.set("vehicle",J::make_string("car"));
        if (i==5) wallet.set("kits",parse_json(R"({"bike":["stock","long","stock","stock","stock"],
                                                   "trail":["stock","climb","stock","stock","stock"]})"));
        wallet.set("ledger",ledger);
        auto bad=state;
        bad.set("economy",wallet);
        rejects([&]{ money::restore(book,bad); });
    }
}

void workshop() {
    namespace fs=std::filesystem;
    using std::string;
    const auto path=fs::path("build/scratch/story-economy")/
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    check(fs::create_directories(path),"Could not isolate story test");
    std::cout<<"[TRACE] "<<path.generic_string()<<'\n';
    const auto root=path/"player-a", other=path/"player-b";
    const auto progress=root/"stories/progress";
    const auto play=progress/"club-run!V3_1!play.json",trial=progress/"club-run!V3_1!trial.json";
    const auto pending=fs::path(play.string()+".tmp");
    const auto saved=[&] {return parse_json_file(play.string());};
    const auto original=fs::path("tools/story/economy.json");
    install_story(original,root);
    StoryWorkshop story;
    auto enabled=[&](const string& id) {
        const auto p=story.page();
        return std::any_of(p.rows.begin(),p.rows.end(),[&](const auto& r){return r.id==id && r.enabled;});
    };
    auto pick=[&](const string& id) {
        if (!enabled(id)) throw std::runtime_error("Missing action "+id+" on "+story.page().title+" "+story.page().body);
        return story.choose(id);
    };
    auto open=[&](const fs::path& profile,const string& key,const string& mode) {
        story.browse(profile.string());
        story.preview_file(key+".json");
        pick(mode);
        check(story.economy(),"Missing economy");
    };
    auto main_story=[&]{open(root,"club-run!V3_1","play");};
    auto fails=[&](auto action) {
        const auto before=to_json_string(saved());
        check(fs::create_directory(pending),"Could not block atomic commit");
        action();
        check(story.page().body.find("未能保存")!=string::npos &&
              to_json_string(saved())==before,"Failed write changed journal or was hidden");
        check(fs::remove(pending),"Missing write blocker");
    };
    main_story();
    check(enabled("choice:tour") && !enabled("debug") && !enabled("ride"),"Incorrect opening state");
    pick("shop");
    fails([&]{pick("buy:bike");});
    check(enabled("buy:bike") && !enabled("equip:bike"),"Failed purchase left vehicle");
    pick("buy:bike");
    pick("equip:bike");
    pick("buy:bike:1:short");
    fails([&]{pick("equip:bike:1:short");});
    check(story.equipment() && story.equipment()->parts.gears=="stock","Failed installation applied");
    pick("equip:bike:1:short");
    check(!enabled("buy:trail") && money::balance(saved())==260,"Insufficient balance");
    pick("ledger");
    check(story.page().rows.size()==2 && story.back() && story.back(),"Missing purchases");
    check(!enabled("choice:tour") && pick("ride")=="close","Balance threshold or ride");
    fails([&]{pick("choice:join");});
    check(enabled("choice:join"),"Write failure advanced story");
    pick("choice:join");
    check(money::balance(saved())==210,"Entry fee");
    auto start=[&](const string& task) {
        check(pick("start")=="start","Missing start command");
        story.start();
        check(story.task()==task,"Unexpected activity");
    };
    auto arrive=[&] {
        start("travel");
        check(story.settle("completed"),"Travel failed");
        start("visit");
    };
    arrive();
    pick("cancel");
    pick("choice:join");
    check(money::balance(saved())==210,"Retry charged two fees");
    arrive();
    fails([&]{story.settle("completed",4200);});
    check(money::balance(saved())==210 && enabled("start"),"Failed reward rollback");
    pick("exit");
    check(!story.playing() && !story.equipment(),"Equipment leaked on exit");
    main_story();
    check(story.equipment() && story.equipment()->parts.gears=="short","Lost purchased build");
    start("visit");
    check(story.target().has_value(),"Visit target missing");
    const auto dest=*story.target();
    check(story.step(1.,dest,0) && !story.settle("completed"),"Visit or duplicate settlement");
    const auto final=saved();
    check(money::balance(final)==400 && final.at("economy").at("ledger").arr_val.size()==5 &&
          final.at("receipts").obj_val.size()==1,"Missing bonus or receipt");
    pick("exit");
    main_story();
    check(money::balance(saved())==400,"Reload paid twice");
    pick("exit");

    open(root,"club-run!V3_1","trial");
    check(!story.equipment() && enabled("choice:tour"),"Trial inherited play");
    pick("shop");
    pick("buy:trail");
    pick("equip:trail");
    check(story.back(),"Trial shop back");
    const auto snapshot=to_json_string(parse_json_file(trial.string()));
    pick("debug");
    pick("retry:signup");
    check(!story.equipment() && enabled("choice:tour"),"Sandbox inherited trial equipment");
    pick("shop");
    pick("buy:bike");
    check(story.back(),"Sandbox back");
    pick("resume-trial");
    check(story.equipment() && story.equipment()->vehicle==VehicleId::Trail &&
          to_json_string(parse_json_file(trial.string()))==snapshot,"Sandbox changed saved trial");
    pick("exit");

    install_story(original,other);
    open(other,"club-run!V3_1","play");
    check(!story.equipment() && enabled("choice:tour"),"Second player inherited assets");
    pick("exit");
    for (const auto& key:{"club-run!V3_2","another!V3_1"}) {
        const string name=key;
        auto work=read_story(original);
        work.set("id",J::make_string(name.substr(0,name.find('!'))));
        work.set("version",J::make_string(name.substr(name.find('!')+1)));
        const auto file=path/(name+".json");
        std::ofstream(file)<<to_json_string(work);
        install_story(file,root);
        open(root,name,"play");
        check(!story.equipment() && enabled("choice:tour"),"Story or revision inherited assets");
        pick("exit");
    }
    check(to_json_string(saved())==to_json_string(final),"Original progress changed");
}
}

int main() try {
    validate_books();
    play();
    workshop();
    std::cout<<"[PASS] Story payments, ownership, equipment and journal replay\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
