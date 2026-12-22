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
    Library() {
        fs::create_directories(root / "stories");
        fs::copy_file("tools/story/example.json", root / "stories/example.json");
    }
    string journal(bool trial) const {
        return (root / "stories/progress" / (trial ? "morning-ride!V2_1!trial.json" : "morning-ride!V2_1!play.json")).string();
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
} // namespace

int main() try {
    journey();
    alternatives();
    attempt_rewards();
    std::cout << "Story travel, visit, trial, courier, choices, rewards, expiry and journal isolation passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
