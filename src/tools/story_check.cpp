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
    run.step(3,{},0);
    pick(run,"inbox");
    pick(run,"mail:invite");
    pick(run,"reply:join");
    pick(run,"choice:lake");
    pick(run,"next");
    check(lib.progress().at("node").as_string()=="end","meeting ending");
    lib.open(run,true);
    run.step(13,{},0);
    check(!offered(run,"choice:lake"),"expired invitation");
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
    check(offered(run,"choice:ride") && !run.unread(),"stay did not unlock option");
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

void legacy_journal() {
    Library lib("old!1",R"({
      "format":"forzero-story","schemaVersion":2,"id":"old","version":"1",
      "requires":["messages"],"contacts":[{"id":"a","name":"Ada"}],
      "conversations":[{"id":"group","contact":"a","title":"Team"}],
      "chapters":[{"id":"day","entry":"intro","nodes":[
       {"id":"intro","type":"dialogue","presentation":"phone","conversation":"group","text":"Ride","next":"end",
        "notifications":[{"id":"invite","conversation":"group","text":"Go?","expiresAfter":5,
          "options":[{"optionId":"join","text":"OK","next":"end"}]}]},
       {"id":"end","type":"end"}]}]})");
    fs::create_directories(lib.root/"stories/progress");
    StoryWorkshop run;
    for (bool trial:{true,false}) {
        std::ofstream(lib.journal(trial),std::ios::binary)
            << R"({"key":"old!1!)" << (trial?"trial":"play") << R"(","chapter":"day","node":"intro",
              "choices":{},"receipts":{},"clock":4,
              "mail":[{"id":"invite","chapter":"day","status":"pending","until":5},
                      {"id":"node:intro","chapter":"day","status":"pending","read":true}]})";
        lib.open(run,trial);
        check(run.unread()==1 && offered(run,"next"),"legacy phone journal");
        pick(run,"inbox");
        pick(run,"mail:invite");
        check(offered(run,"reply:join"),"lost legacy invitation");
        if (trial) {
            run.step(1,{},0);
            check(!offered(run,"reply:join"),"lost legacy deadline");
        } else {
            pick(run,"reply:join");
            check(lib.progress().at("node").as_string()=="end","legacy reply did not advance");
        }
        run.pause();
    }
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
        legacy_journal();
        std::cout<<"Standalone story queue, conditions, replies, expiry, validation and journal isolation passed\n";
        return 0;
    }
    if (argc!=1) throw std::runtime_error("Usage: forzero_story_check [--standalone]");
    playable_sample();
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
