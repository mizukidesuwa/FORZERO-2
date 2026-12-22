#pragma once

#include "app/ride_events.hpp"
#include "online/friends.hpp"
#include "race/playback.hpp"
#include "race/career.hpp"
#include "race/phone.hpp"
#include "race/venues.hpp"
#include "race/arcade.hpp"
#include "race/story_workshop.hpp"
#include <filesystem>
#include <ctime>

namespace forzero {
struct Journey {
    enum Screen { Closed, Handset, Places, Shop, Challenge, Workshop, Skins, Room, PlaybackMenu };
    SkinStudio skins;
    FriendsRoom friends;
    Playback playback;
    bool online_race=false, seeking=false;
    RideMode online_prior_mode=RideMode::Standard;
    int64_t seek_id=0;
    Screen screen=Closed;
    JourneyView view;
    VenueSession venues;
    bool offer_hidden=false;
    Phone phone;
    StoryWorkshop story;
    ActivityProgress story_progress;
    BudgetChallenges budget;
    std::string phone_file, result, last_alert;
    bool story_map=false;
    bool writable=false, returning=false, pending_story=false, pending_dialog=false;
    double save_clock=0, free_minute=0;
    std::optional<bool> original_weather;
    struct Setup { VehicleId vehicle; BikeParts parts; BudgetClass budget; bool rain; int density; DrivingTuning tuning; };
    std::optional<Setup> prior;

    bool load(const std::string& dir) {
        budget.load(dir);
        phone_file=(std::filesystem::path(dir)/"phone.json").string();
        writable=!std::filesystem::exists(phone_file) || phone.load(phone_file);
        return writable;
    }
    bool save() {
        save_clock=0;
        return phone_file.empty() || (writable && phone.save(phone_file));
    }
    double& minute() { return phone.active() ? phone.game_minute() : free_minute; }
    bool open() const { return screen!=Closed; }
    void show(Screen next) {
        if (screen==Skins && next!=Skins) skins.cancel();
        if (screen==Shop && next!=Shop) venues.close();
        if (next==Shop && !phone.active()) {
            const auto now=std::time(nullptr);
            if (const auto* local=std::localtime(&now)) free_minute=60*local->tm_hour+local->tm_min;
        }
        screen=next;
        view={};
    }
    void refresh(const BudgetContext& ctx,const Rider& rider) {
        const auto& map=ctx.world.campus();
        auto& p=view.page;
        switch (screen) {
        case Handset:
            p=phone.page(map,rider.speed,rider.travel);
            if (phone.story_home() && !phone.active())
                p.rows.push_back({"剧情工坊","读取本地作品，正式游玩或试演","workshop"});
            if (phone.home() && story.playing())
                p.rows.insert(p.rows.begin(),{"继续剧情","查看消息、日程和当前任务","continue"});
            break;
        case Room: p=friends.page(ctx); break;
        case PlaybackMenu: p=playback.menu(); break;
        case Skins: p=skins.page(); break;
        case Workshop: p=story.page(); break;
        case Places:
            p=venues.places(map,rider.position,true,phone.ledger());
            if (offer_hidden) p.phone.offer={};
            break;
        case Shop: p=venues.page(minute(),phone.ledger()); break;
        case Challenge:
            p=budget.page(ctx);
            p.rows.push_back({"前往车库","调整配装后按 Q 返回挑战","garage"});
            break;
        default: return;
        }
        if (view.focus>=int(p.rows.size())) view.focus=0;
        if (!p.rows.empty() && !p.rows[view.focus].enabled) {
            for (int i=0;i<int(p.rows.size());++i) if (p.rows[i].enabled) { view.focus=i; break; }
        }
    }
    void decorate(HudState& s, const MapWorldQuery& world, const Rider& r, const RideEvents& e) {
        if (open()) {
            s.journey=&view;
            s.handset=screen==Handset || screen==Places ||
                (screen==Workshop && view.page.phone.app!=HandsetContent::None);
            if (s.handset && phone.active()) {
                const int minutes=int(phone.minute())%1440;
                const auto two=[](int n){return (n<10?"0":"")+std::to_string(n);};
                s.clock_label=two(minutes/60)+":"+two(minutes%60);
                s.clock_minute=minutes;
            }
            if (screen==Shop && venues.id()=="dila-dx") s.arcade=&venues;
        }
        s.challenge_result=result;
        if (!s.can_navigate) return;
        s.phone_available=true;
        s.unread=phone.unread()+story.unread();
        if (e.bus.nearby(r.position)<0) s.venue_prompt=venues.prompt(world.campus(),r.position,r.speed);
        if (story.playing()) {
            s.story_hint=story.hint();
            if (auto p=story.target(); p && !s.navigation) s.marker=p;
        }
        if (phone.active()) {
            s.story_hint=phone.hint();
            if (auto target=phone.target(); target && !s.navigation) s.marker=*target;
        }
        if (!s.navigation && s.marker && (phone.active() || story.running()))
            s.guide_path=&e.navigation.guide().line;
    }
};
} // namespace forzero
