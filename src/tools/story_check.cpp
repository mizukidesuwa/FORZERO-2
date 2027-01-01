#include "race/story_workshop.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>

namespace {
using namespace forzero;
using std::string;
namespace fs = std::filesystem;

void check(bool ok, const string& why) {
    if (!ok) throw std::runtime_error(why);
}

bool offered(const StoryWorkshop& story, const string& id) {
    auto p = story.page();
    return std::any_of(p.rows.begin(), p.rows.end(), [&](auto& r){ return r.enabled && r.id == id; });
}

string pick(StoryWorkshop& story, const string& id) {
    check(offered(story, id), "missing row " + id + " on " + story.page().title + " " + story.page().body);
    return story.choose(id);
}

struct Library {
    fs::path root = fs::temp_directory_path() / ("test-story-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    string key;
    Library(string name="morning-ride!V2_1",const string& source={}) : key(std::move(name)) {
        fs::create_directories(root / "stories");
        if (!source.empty()) std::ofstream(root / "stories/example.json",std::ios::binary)<<source;
        else fs::copy_file("tools/story/example.json", root / "stories/example.json");
    }
    string journal(bool trial) const {
        return (root / "stories/progress" / (key+(trial ? "!trial.json" : "!play.json"))).string();
    }
    JsonValue progress(bool trial = false) const { return parse_json_file(journal(trial)); }
    void open(StoryWorkshop& story, bool trial = false) const {
        story.browse(root.string());
        pick(story,"file:0");
        pick(story,trial ? "trial" : "play");
        check(story.playing(), "failed to load example story");
    }
    ~Library() {
        std::error_code ec;
        for (const auto& file : {fs::path(journal(true)),fs::path(journal(false)),root/"stories/example.json",
                                 root/"stories/progress",root/"stories",root})
            fs::remove(file, ec);
    }
};

void start(StoryWorkshop& story, const string& task) {
    check(pick(story, "start") == "start", "no start command");
    story.start();
    check(story.task() == task && story.map() == "whut", "wrong task " + task);
}

void to_visit(StoryWorkshop& story) {
    pick(story,"next");
    pick(story,"choice:yes");
    start(story,"travel");
    check(story.settle("completed"), "travel result");
    check(!story.settle("completed"), "duplicate result");
    start(story,"visit");
}

void journey() {
    Library lib;
    StoryWorkshop run;
    lib.open(run);
    check(run.unread() > 0 && run.hint().find("07:30") != string::npos, "initial mail or schedule");
    check(run.page().format==JourneyPage::Message,"instant message presentation");
    pick(run,"schedule");
    check(run.preview("place:breakfast","whut","whut-1").has_value() &&
          !run.preview("place:breakfast","whut","whut-2") &&
          !run.preview("place:breakfast","yuehai","whut-1"), "map ownership");
    check(run.page().body.find("智苑食堂") != string::npos && run.back(), "schedule landmark");
    pick(run,"inbox");
    pick(run,"mail:invite");
    check(run.preview("place","whut","whut-1").has_value(), "letter place");
    check(offered(run,"reply:pass") && run.back() && run.back(), "unanswered invitation");
    to_visit(run);
    auto dest = run.target();
    check(dest.has_value(), "visit location");
    check(!run.step(.64,*dest,0) && !run.step(.1,*dest,1.16), "speed gate");
    check(!run.step(.5,*dest,0), "stopped time reset");
    auto bridge=*dest;
    bridge.y+=10.01;
    check(!run.step(4.0,bridge,0,1.23) && lib.progress().at("visit").at("heading").as_number()==1.23,
          "three-dimensional arrival and four-second checkpoint");
    int before = lib.progress().at("count").as_int();
    run.pause();
    lib.open(run);
    check(!run.running() && lib.progress().at("node").as_string() == "visit", "restart visit");
    start(run,"visit");
    check(lib.progress().at("count").as_int() > before, "stale attempt id");
    check(!run.restore_visit([](Vec3){return false;}),"unsafe visit restore");
    auto restored=run.restore_visit([](Vec3){return true;});
    check(restored && restored->pos.y==bridge.y && restored->heading==1.23 &&
          std::abs(restored->elapsed-5.24)<1e-9,"visit did not resume");
    auto far = *dest;
    far.x += 10.01;
    check(!run.step(1,far,0) && !run.step(.64,*dest,1.15) && run.step(.02,*dest,0), "arrival hold");
    check(lib.progress().at("timeMs").as_int()==6900 && lib.progress().at("visit").is_null(),"visit lifetime");
    check(run.parameters().at("budget").as_int() == 400, "budget");
    start(run,"time-trial");
    check(run.settle("completed",60000), "inclusive limit");
    start(run,"courier");
    check(run.parameters().at("landmarkId").as_string() == "dorm", "targeted courier");
    check(run.settle("completed",12345), "courier finish");
    auto saved = lib.progress();
    check(saved.at("chapter").as_string() == "later" && saved.at("node").as_string() == "finish" &&
          saved.at("choices").at("reply").as_string() == "yes" && saved.at("receipts").obj_val.size() == 1,
          "journal or rewards");
    check(pick(run,"exit") == "close" && !run.playing(), "exit");
    lib.open(run,true);
    check(offered(run,"next") && lib.progress(true).at("receipts").obj_val.empty(), "trial inherited progress");
    run.step(89.99,{},0);
    run.pause();
    lib.open(run,true);
    pick(run,"inbox");
    pick(run,"mail:invite");
    check(offered(run,"reply:pass"), "early expiry");
    run.step(.02,{},0);
    check(!offered(run,"reply:pass") && run.page().body.find("已过期") != string::npos, "expiry");
    run.choose("reply:pass");
    check(lib.progress(true).at("node").as_string() == "wake", "stale reply");
    lib.open(run);
    check(to_json_string(lib.progress()) == to_json_string(saved), "trial wrote to regular progress");
    check(!run.running() && !offered(run,"start") && !run.settle("completed"), "duplicate reward on restore");
}

void alternatives() {
    Library lib;
    StoryWorkshop run;
    lib.open(run);
    pick(run,"inbox");
    pick(run,"mail:invite");
    pick(run,"reply:pass");
    check(lib.progress().at("node").as_string() == "finish" &&
          lib.progress().at("choices").at("mail:invite").as_string() == "pass", "declined invitation");
    lib.open(run,true);
    to_visit(run);
    auto target = run.target();
    check(target && run.step(.65,*target,0), "visit elapsed");
    start(run,"time-trial");
    check(run.settle("completed",60001) && lib.progress(true).at("node").as_string() == "finish", "fallback");
    run.pause();
    // A rejected journal must remain intact even after another browse.
    std::ofstream(lib.journal(true)) << "{}";
    run.browse(lib.root.string());
    pick(run,"file:0");
    pick(run,"trial");
    check(!run.playing() && lib.progress(true).obj_val.empty(), "bad journal overwritten");
}

void attempt_rewards() {
    Library lib;
    auto path = lib.root / "stories/example.json";
    std::ifstream input(path, std::ios::binary);
    string source(std::istreambuf_iterator<char>(input), {});
    input.close();
    auto token = source.find("\"chapter\"");
    check(token != string::npos, "missing chapter reward");
    source.replace(token, 9, "\"attempt\"");
    std::ofstream(path, std::ios::binary) << source;

    StoryWorkshop run;
    lib.open(run);
    pick(run,"next");
    pick(run,"choice:no");
    check(lib.progress().at("receipts").obj_val.empty(), "attempt reward without activity");
    lib.open(run,true);
    to_visit(run);
    auto target = run.target();
    check(target && run.step(.65,*target,0), "visit failed");
    start(run,"time-trial");
    pick(run,"cancel");
    auto saved = lib.progress(true);
    check(!run.running() && saved.at("result").as_string() == "cancelled" &&
          saved.at("node").as_string() == "finish" && saved.at("receipts").obj_val.size() == 1,
          "cancel branch or attempt reward");
    check(!run.settle("completed",50000), "cancelled attempt settled twice");
    lib.open(run,true);
    check(to_json_string(saved) == to_json_string(lib.progress(true)), "reopened attempt receipt");
}
void playable_sample() {
    std::ifstream file("tools/story/letters.json",std::ios::binary);
    if (!file) throw std::runtime_error("Missing letters sample");
    const string source(std::istreambuf_iterator<char>(file),{});
    Library lib("lake-letters!1",source);
    StoryWorkshop run;
    lib.open(run);
    check(!offered(run,"choice:lake") && offered(run,"choice:solo"),"early meeting");
    auto check_inbox=[&](int weather,int invite) {
        const auto page=run.page();
        auto badge=[&](const string& id) {
            for (const auto& row:page.rows) if (row.id==id) return row.badge;
            throw std::runtime_error("missing message "+id);
        };
        check(run.unread()==weather+invite && badge("mail:weather")==weather && badge("mail:invite")==invite,
              "unread count or per-message badges");
    };
    run.step(3,{},0);
    pick(run,"inbox");
    check_inbox(1,1);
    pick(run,"mail:weather");
    check(run.page().body=="雨停了。" && run.back(),"weather preview");
    check_inbox(0,1);
    run.pause();
    lib.open(run);
    pick(run,"inbox");
    check_inbox(0,1);
    pick(run,"mail:invite");
    check(!run.unread(),"opened invitation still unread");
    pick(run,"reply:join");
    run.pause();
    lib.open(run);
    pick(run,"inbox");
    check_inbox(0,0);
    pick(run,"mail:invite");
    check(!offered(run,"reply:join") && run.page().body.find("一起走")!=string::npos &&
          run.back() && run.back(),"answered invitation after restart");
    pick(run,"choice:lake");
    pick(run,"next");
    check(lib.progress().at("node").as_string()=="end","meeting ending");
    lib.open(run,true);
    run.step(3,{},0);
    pick(run,"inbox");
    pick(run,"mail:weather");
    check(run.back() && run.back(),"return from weather");
    run.step(10,{},0);
    run.pause();
    lib.open(run,true);
    pick(run,"inbox");
    check_inbox(0,1);
    pick(run,"mail:invite");
    check(!run.unread() && !offered(run,"reply:join") && run.page().body.find("已过期")!=string::npos,
          "unopened invitation at expiry");
    run.choose("reply:join");
    check(run.back() && run.back() && !offered(run,"choice:lake") &&
          !lib.progress(true).at("facts").has("team"),"stale reply to expired invitation");
    pick(run,"choice:solo");
    check(lib.progress(true).at("node").as_string()=="end","solo ending");
}

void independent_story() {
    constexpr auto source=R"({
      "format":"forzero-story","schemaVersion":2,"id":"letters","version":"1",
      "requires":["messages"],"contacts":[{"id":"a","name":"Ada"}],
      "conversations":[{"id":"group","contact":"a","title":"Team"}],
      "chapters":[{"id":"day","entry":"intro","nodes":[
        {"id":"intro","type":"dialogue","text":"Ride","next":"pick","setFacts":{"route":"lake"},
         "notifications":[
          {"id":"ask","conversation":"group","text":"Go?","afterSeconds":3,"expiresAfter":4,
           "when":{"weather":"dry"},"options":[
            {"optionId":"yes","text":"Go","stay":true,"setFacts":{"plan":"go"}},
            {"optionId":"no","text":"Pass","stay":true,"when":{"route":"hill"}}]},
          {"id":"forecast","conversation":"group","text":"Sunny","afterSeconds":2,
           "when":{"route":"lake"},"setFacts":{"weather":"dry"}},
          {"id":"skip","conversation":"group","text":"Rain","afterSeconds":3,"when":{"weather":"wet"}},
          {"id":"second","conversation":"group","text":"Meet?","afterSeconds":4,
           "options":[{"optionId":"yes","text":"OK","stay":true,"setFacts":{"meeting":"yes"}}]},
          {"id":"later","conversation":"group","text":"Wait","afterSeconds":20}]},
        {"id":"pick","type":"choice","options":[
          {"optionId":"ride","text":"Ride","when":{"plan":"go"},"setFacts":{"plan":"done"},"next":"end"},
          {"optionId":"leave","text":"Leave","next":"end"}]},
        {"id":"end","type":"end"}]}]})";
    Library lib("letters!1",source);
    StoryWorkshop run;
    lib.open(run);
    check(!run.unread() && !offered(run,"inbox"),"premature delivery");
    pick(run,"next");
    run.step(1,{},0);
    run.pause();
    lib.open(run);
    check(lib.progress().at("waiting").as_array().size()==5,"queue lost on reload");
    run.step(2,{},0);
    check(run.unread()==2 && !offered(run,"choice:ride"),"ordered delivery and condition");
    run.choose("choice:ride");
    pick(run,"inbox");
    check(!offered(run,"mail:skip"),"skipped mail");
    pick(run,"mail:ask");
    check(!offered(run,"reply:no"),"conditional reply");
    run.choose("reply:no");
    pick(run,"reply:ask:yes");
    check(offered(run,"choice:ride") && run.unread()==1,"reply should leave the forecast unread");
    run.pause();
    lib.open(run);
    pick(run,"inbox");
    pick(run,"mail:ask");
    check(!offered(run,"reply:ask:yes") && run.page().body.find("你回复了")!=string::npos,"answered twice");
    run.choose("reply:ask:yes");
    check(run.back() && run.back(),"return to choice");
    pick(run,"choice:ride");
    run.step(30,{},0);
    run.pause();
    const auto saved=lib.progress();
    check(saved.at("node").as_string()=="end" && saved.at("waiting").as_array().empty() &&
          saved.at("mail").as_array().size()==2 && saved.at("facts").at("plan").as_string()=="done",
          "late delivery after chapter end");
    lib.open(run,true);
    run.step(7,{},0);
    pick(run,"inbox");
    pick(run,"mail:ask");
    check(!offered(run,"reply:ask:yes") && !lib.progress(true).at("facts").has("plan"),"exclusive timeout or trial leak");
    check(run.back(),"back to inbox");
    pick(run,"mail:second");
    run.choose("reply:ask:yes");
    check(offered(run,"reply:second:yes") && !lib.progress(true).at("facts").has("meeting"),"stale reply crossed threads");
    run.pause();

    // Invalid state and duplicate delivered events must never replace a journal.
    for (int mode:{0,1,2}) {
        auto corrupt=saved;
        if (mode==0) {
            auto mail=saved.at("mail");
            mail.arr_val.push_back(saved.at("mail").arr_val.front());
            corrupt.set("mail",mail);
        } else corrupt.set("facts",parse_json(mode==1?R"({"plan":false})":R"({"plan":"invented"})"));
        std::ofstream(lib.journal(false),std::ios::binary)<<to_json_string(corrupt);
        run.browse(lib.root.string());
        pick(run,"file:0");
        pick(run,"play");
        check(!run.playing() && to_json_string(lib.progress())==to_json_string(corrupt),"bad journal overwritten");
    }

    for (auto [from,to]:std::initializer_list<std::pair<string,string>>{
            {"\"afterSeconds\":3","\"afterSeconds\":-1"},{"\"afterSeconds\":3","\"afterSeconds\":0.5"},
            {"\"afterSeconds\":3","\"afterSeconds\":86401"},{"\"stay\":true","\"stay\":1"},
            {"\"stay\":true","\"stay\":true,\"next\":\"end\""},{"\"route\":\"lake\"","\"Route\":\"lake\""},
            {"\"weather\":\"dry\"","\"weather\":false"},{"\"plan\":\"go\"","\"plan\":\"go\",\"plan\":\"no\""}}) {
        string invalid=source;
        invalid.replace(invalid.find(from),from.size(),to);
        std::ofstream(lib.root/"stories/example.json",std::ios::binary)<<invalid;
        run.browse(lib.root.string());
        pick(run,"file:0");
        check(!offered(run,"play"),"accepted invalid field "+to);
    }
}

void author_debug() {
    const string source=R"({
      "format":"forzero-story","schemaVersion":3,"id":"draft","version":"1",
      "economy":{"initialBalance":30},
      "chapters":[{"id":"sun","entry":"signup","nodes":[
        {"id":"signup","type":"choice","income":5,"setFacts":{"weather":"dry"},"options":[
          {"optionId":"paid","text":"Race","when":{"weather":"wet","team":"yes"},"minBalance":60,"next":"done"},
          {"optionId":"skip","text":"Ride","fee":10,"income":2,"next":"done"}]},
        {"id":"done","type":"end","rewards":[{"id":"finish","scope":"chapter"}],"nextChapter":"moon"}]},
        {"id":"moon","entry":"night","nodes":[
          {"id":"night","type":"dialogue","text":"After dark","next":"home"},
          {"id":"home","type":"end"}]}]})";
    Library lib("draft!1",source);
    StoryWorkshop run;
    lib.open(run);
    const auto regular=to_json_string(lib.progress());
    check(!offered(run,"debug"),"author tools in regular story");
    run.choose("debug");
    run.choose("retry:home");
    check(offered(run,"choice:skip") && !offered(run,"resume-trial"),"debug commands escaped trial");
    lib.open(run,true);
    pick(run,"debug");
    pick(run,"debug:facts");
    check(run.page().body.find("weather = dry")!=string::npos && run.back(),"debug variables");
    pick(run,"debug:conditions");
    const auto body=run.page().body;
    for (const auto* fragment:{"paid","wet","dry","team","未设置","余额不足","60","35"})
        check(body.find(fragment)!=string::npos,string("missing condition diagnostic ")+fragment);
    pick(run,"debug:");
    check(run.back(),"read trial");
    pick(run,"choice:skip");
    const auto trial=to_json_string(lib.progress(true));
    pick(run,"debug");
    pick(run,"debug:rewards");
    check(run.page().body.find("finish")!=string::npos && run.back(),"reward source");
    pick(run,"debug:ledger");
    const auto ledger=run.page();
    check(ledger.rows.size()>=2 && ledger.rows.front().title.find("signup:skip")!=string::npos &&
          ledger.rows.front().detail.find("27")!=string::npos && run.back(),"debug ledger");
    pick(run,"debug:chapters");
    pick(run,"debug:chapter:sun");
    run.choose("retry:home");
    pick(run,"retry:signup");
    check(offered(run,"resume-trial") && !offered(run,"exit"),"chapter retry persisted");
    pick(run,"debug");
    pick(run,"debug:conditions");
    check(run.page().body.find("35")!=string::npos && run.back(),"chapter did not restart funds");
    pick(run,"debug:chapters");
    pick(run,"debug:chapter:moon");
    pick(run,"retry:home");
    pick(run,"debug");
    pick(run,"debug:facts");
    check(run.page().body.find("weather")==string::npos && run.back(),"node inherited trial variables");
    pick(run,"retry:home");
    pick(run,"resume-trial");
    check(offered(run,"next") && !offered(run,"resume-trial"),"restore trial location");
    run.pause();
    check(to_json_string(lib.progress())==regular && to_json_string(lib.progress(true))==trial,
          "debug altered a saved run");

    auto reject=[&](const string& token,const string& replacement,std::initializer_list<string> details) {
        auto broken=source;
        broken.replace(broken.find(token),token.size(),replacement);
        Library bad("draft!1",broken);
        StoryWorkshop test;
        test.browse(bad.root.string());
        pick(test,"file:0");
        check(!offered(test,"play") && !offered(test,"trial"),"accepted "+replacement);
        const auto message=test.page().body;
        for (const auto& detail:details)
            check(message.find(detail)!=string::npos,"missing "+detail+" in "+message);
    };
    reject(R"("schemaVersion":3)",R"("schemaVersion":2)",{"第三版"});
    reject(R"("economy":{"initialBalance":30},)","",{"sun","signup","income"});
    reject(R"("income":5)",R"("fee":5)",{"sun","signup","fee"});
    reject(R"("minBalance":60)",R"("minBalance":-1)",{"sun","signup","paid","minBalance"});
    reject(R"("fee":10)",R"("fee":2.5)",{"sun","signup","skip","fee"});
    reject(R"("fee":10)",R"("fee":1,"fee":1)",{"signup","skip","fee"});
    reject(R"("next":"done")",R"("next":"missing")",{"sun","signup","paid","missing"});
    reject(R"("entry":"night")",R"("entry":"missing")",{"moon","entry","missing"});
    reject(R"("nextChapter":"moon")",R"("nextChapter":"bad")",{"sun","done","bad"});
}

void debug_club_run() {
    std::ifstream input("tools/story/economy.json",std::ios::binary);
    check(bool(input),"missing club story");
    const string source(std::istreambuf_iterator<char>(input),{});
    Library lib("club-run!V3_1",source);
    StoryWorkshop run;
    lib.open(run);
    pick(run,"shop");
    pick(run,"buy:trail");
    pick(run,"equip:trail");
    check(run.back() && pick(run,"exit")=="close","regular club shop");
    const auto original=to_json_string(lib.progress());

    lib.open(run,true);
    pick(run,"choice:join");
    start(run,"travel");
    check(!offered(run,"debug") && run.settle("completed"),"debug during activity");
    pick(run,"debug");
    pick(run,"debug:facts");
    check(run.page().body.find("signup = yes")!=string::npos && run.back(),"club signup");
    pick(run,"debug:conditions");
    check(run.page().body.find("150")!=string::npos && run.back() && run.back(),"club income preview");
    run.start();
    check(!run.running(),"personal vehicle used for club ride");
    pick(run,"shop");
    pick(run,"buy:bike");
    pick(run,"equip:bike");
    check(run.back(),"club kit");
    start(run,"visit");
    check(run.target() && run.step(1,*run.target(),0),"club arrival");
    const auto trial=to_json_string(lib.progress(true));
    pick(run,"debug");
    pick(run,"debug:rewards");
    check(run.page().body.find("leader")!=string::npos && run.back(),"club chapter receipt");
    pick(run,"debug:ledger");
    const auto ledger=run.page();
    check(ledger.rows.size()==5 && ledger.rows[0].title.find("done")!=string::npos &&
          ledger.rows[0].detail.find("540")!=string::npos && ledger.rows[1].title.find("delivery:1")!=string::npos &&
          ledger.rows[1].detail.find("500")!=string::npos && ledger.rows[3].title.find("signup:join")!=string::npos &&
          ledger.rows[3].detail.find("450")!=string::npos && run.back(),"club debug ledger sources");
    pick(run,"debug:chapters");
    pick(run,"debug:chapter:first");
    pick(run,"retry:delivery");
    pick(run,"debug");
    pick(run,"debug:conditions");
    const auto missing=run.page().body;
    check(missing.find("signup")!=string::npos && missing.find("未设置")!=string::npos &&
          missing.find("500")!=string::npos && run.back() && run.back(),"isolated club retry condition");
    pick(run,"resume-trial");
    run.pause();
    check(to_json_string(lib.progress(true))==trial && to_json_string(lib.progress())==original,
          "club debug affected saved runs");
    lib.open(run);
    check(run.equipment() && run.equipment()->vehicle==VehicleId::Trail && !offered(run,"choice:tour"),
          "club debug affected regular equipment or balance");

    auto broken=source;
    const string ref=R"("travel")";
    broken.replace(broken.find(ref),ref.size(),R"("missing-node")");
    Library invalid("club-run!V3_1",broken);
    StoryWorkshop rejected;
    rejected.browse(invalid.root.string());
    pick(rejected,"file:0");
    check(!offered(rejected,"play"),"invalid club reference accepted");
    const auto message=rejected.page().body;
    for (const auto* part:{"first","signup","join","missing-node"})
        check(message.find(part)!=string::npos,"club reference diagnostic "+message);
}

void activity_reply() {
    Library lib;
    const auto path=lib.root/"stories/example.json";
    std::ifstream input(path,std::ios::binary);
    string source(std::istreambuf_iterator<char>(input),{});
    input.close();
    auto insert=[&](string token,string value){source.insert(source.find(token)+token.size(),value);};
    insert("\"options\":[",R"({"optionId":"join","text":"OK","stay":true,"setFacts":{"team":"club"}},)");
    insert("\"branches\":[",R"({"status":"completed","when":{"team":"club"},"setFacts":{"finish":"club"},"next":"order"},)");
    std::ofstream(path,std::ios::binary)<<source;
    StoryWorkshop run;
    lib.open(run);
    to_visit(run);
    pick(run,"inbox");
    pick(run,"mail:invite");
    check(!offered(run,"reply:pass"),"redirect during activity");
    run.choose("reply:pass");
    pick(run,"reply:join");
    check(run.task()=="visit" && offered(run,"ride"),"stay interrupted visit");
    auto target=run.target();
    check(target && run.step(.65,*target,0),"visit after reply");
    start(run,"time-trial");
    check(run.settle("completed",60001) && lib.progress().at("facts").at("finish").as_string()=="club",
          "conditional result branch");
    start(run,"courier");
}
} // namespace

int main(int argc,char** argv) try {
    if (argc==2 && std::string_view(argv[1])=="--standalone") {
        independent_story();
        author_debug();
        std::cout<<"Standalone story queue, conditions, replies, expiry, author debug, validation and journal isolation passed\n";
        return 0;
    }
    if (argc!=1) throw std::runtime_error("Usage: forzero_story_check [--standalone]");
    playable_sample();
    debug_club_run();
    activity_reply();
    journey();
    alternatives();
    attempt_rewards();
    std::cout << "Story travel, visit, trial, courier, choices, rewards, expiry and journal isolation passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
