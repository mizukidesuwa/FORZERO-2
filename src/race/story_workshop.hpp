#pragma once

#include "race/journey_page.hpp"
#include "core/json.hpp"
#include "core/math.hpp"
#include "career/runtime.hpp"
#include "race/story_economy.hpp"
#include <filesystem>
#include <optional>

namespace forzero {
// External packages are data only. A draft and a regular playthrough never share a journal.
class StoryWorkshop {
public:
    void browse(const std::string& root);
    void preview_file(const std::string& name);
    JourneyPage page() const;
    std::string choose(const std::string& id);
    bool back();
    bool playing() const { return !state_.is_null(); }
    bool running() const { return !task_.empty(); }
    bool economy() const { return playing() && story_economy::enabled(book_); }
    std::optional<story_economy::Equipment> equipment() const {
        return economy()?story_economy::equipped(state_):std::nullopt;
    }
    const std::string& task() const { return task_; }
    const JsonValue& parameters() const;
    bool step(double dt,Vec3 pos,double speed,double heading=0);
    bool settle(const std::string& status,double ms=0);
    void start();
    struct Visit { Vec3 pos; double heading,elapsed; };
    std::optional<Visit> restore_visit(const std::function<bool(Vec3)>& safe);
    void pause();
    void resume() { screen_=Read; }
    std::string hint() const;
    int unread() const;
    std::optional<Vec3> target() const;
    std::string map() const;
    std::optional<Vec3> preview(std::string_view id,std::string_view campus,std::string_view revision) const;
    void error(std::string message) { notice_=std::move(message); }
private:
    enum Screen { Library, Modes, Read, Inbox, Letter, Schedule, Shop, Ledger, Debug };
    Screen screen_=Library;
    std::filesystem::path root_,save_;
    std::vector<std::filesystem::path> works_;
    JsonValue book_, state_;
    std::string notice_,letter_,task_;
    career::Timeline timeline_;
    career::Arrival arrival_;
    double elapsed_=0, saved_=0;
    bool trial_=false;
    bool sandbox_=false;
    std::string debug_tab_;
    struct Checkpoint { JsonValue state; career::Timeline timeline; };
    std::optional<Checkpoint> committed_;
    void begin(const std::string& key,const std::string& node);
    bool needs_vehicle() const;
    const JsonValue& current() const;
    const JsonValue& notification(const std::string& id, std::string_view chapter={}) const;
    void schedule(const JsonValue& note,double at);
    void restore(const std::string& key);
    void enter(std::string node);
    bool save();
};
}
