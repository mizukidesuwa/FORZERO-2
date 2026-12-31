#include "app/journey.hpp"
#include "world/map_library.hpp"
#include "sim/bike_build.hpp"
#include <cmath>

namespace forzero {

bool Journey::load(const std::string& dir) {
    budget.load(dir);
    phone_file = (std::filesystem::path(dir) / "phone.json").string();
    writable = !std::filesystem::exists(phone_file) || phone.load(phone_file);
    return writable;
}

bool Journey::save() {
    save_clock = 0;
    return phone_file.empty() || (writable && phone.save(phone_file));
}

void Journey::show(Screen next) {
    if (screen == Skins && next != Skins) skins.cancel();
    if (screen == Shop && next != Shop) venues.close();
    if (next == Shop && !phone.active()) {
        const auto now = std::time(nullptr);
        if (const auto* local = std::localtime(&now))
            free_minute = 60 * local->tm_hour + local->tm_min;
    }
    screen = next;
    view = {};
}

void Journey::refresh(const BudgetContext& ctx, const Rider& rider) {
    const auto& map = ctx.world.campus();
    auto& p = view.page;
    switch (screen) {
    case Handset:
        p = phone.page(map, rider.speed, rider.travel);
        if (phone.story_home() && !phone.active())
            p.rows.push_back({"剧情工坊", "读取本地作品，正式游玩或试演", "workshop"});
        if (phone.home() && story.playing())
            p.rows.insert(p.rows.begin(), {"继续剧情", "查看消息、日程和当前任务", "continue"});
        if (phone.home()) {
            p.rows.push_back({"探索", "查看本图的路段和入口", "explore"});
            p.rows.push_back({"成就", "查看荣誉与收藏", "honors"});
            p.rows.push_back({"联机", "实时联机与友人对战", "community"});
            p.rows.push_back({"骑行记录", "本次与累计里程", "ride-log"});
            p.rows.push_back({"音乐", "原声与本地音乐", "music"});
        }
        break;
    case Room:
        p = friends.page(ctx);
        break;
    case PlaybackMenu:
        p = playback.menu(manual_available);
        p.format = JourneyPage::Directory;
        break;
    case Skins:
        p = skins.page();
        p.format = JourneyPage::Directory;
        break;
    case Workshop:
        p = story.page();
        break;
    case Places:
        p = venues.places(map, rider.position, true, phone);
        if (offer_hidden) p.phone.offer = {};
        break;
    case Shop:
        p = venues.page(phone, free_minute);
        break;
    case Challenge:
        p = budget.page(ctx);
        p.format = JourneyPage::Budget;
        if(budget.exchange()) {
#if defined(__ANDROID__) || defined(__ENVIRONMENT_IPHONE_OS_VERSION_MIN_REQUIRED__)
            p.rows.insert(p.rows.begin()+1,{"系统分享","打开分享面板，由你选择接收方","share-document"});
#else
            p.body+="\n另存后可在系统文件管理器中分享。";
#endif
        }
        break;
    default:
        return;
    }
    if (view.focus >= int(p.rows.size())) view.focus = 0;
    if (!p.rows.empty() && !p.rows[view.focus].enabled) {
        for (int i = 0; i < int(p.rows.size()); ++i) {
            if (p.rows[i].enabled) {
                view.focus = i;
                break;
            }
        }
    }
}

void Journey::decorate(HudState& s, const MapWorldQuery& world, const Rider& r, const RideEvents& e) {
    if (open()) {
        s.journey.view = &view;
        s.journey.handset = screen == Handset || screen == Places || screen == Music ||
            (screen == Workshop && view.page.phone.app != HandsetContent::None);
        if (s.journey.handset && phone.active()) {
            const int minutes = int(phone.minute()) % 1440;
            const auto two = [](int n) { return (n < 10 ? "0" : "") + std::to_string(n); };
            s.env.clock_label = two(minutes / 60) + ":" + two(minutes % 60);
            s.env.clock_minute = minutes;
        }
        if (screen == Shop && venues.id() == "dila-dx") s.journey.arcade = &venues;
    }
    s.journey.challenge_result = result;
    if (!s.events.can_navigate) return;
    s.journey.phone_available = true;
    s.journey.unread = phone.unread() + story.unread();
    if (e.bus.nearby(r.position) < 0) s.journey.venue_prompt = venues.prompt(world.campus(), r.position, r.speed);
    if (story.playing()) {
        s.journey.story_hint = story.hint();
        if (auto p = story.target(); p && !s.events.navigation) s.events.marker = p;
    }
    if (phone.active()) {
        s.journey.story_hint = phone.hint();
        if (auto target = phone.target(); target && !s.events.navigation) s.events.marker = *target;
    }
    if (!s.events.navigation && s.events.marker && (phone.active() || story.running()))
        s.events.guide_path = &e.navigation.guide().line;
}

void Journey::save_day_into(JourneyIntent& intent) {
    if (!save()) intent.toast = "无法保存剧情，原有进度已保留";
}

void Journey::transition(Screen next, const BudgetContext& ctx, const Rider& rider, JourneyIntent& intent) {
    show(next);
    refresh(ctx, rider);
    intent.screen_changed = true;
}

void Journey::suspend_day_into(JourneyIntent& intent) {
    if (!phone.active()) return;
    phone.suspend();
    if (original_weather) {
        intent.set_rain = *original_weather;
        original_weather.reset();
    }
    save_day_into(intent);
}

JourneyIntent Journey::suspend_day() {
    JourneyIntent intent;
    suspend_day_into(intent);
    return intent;
}

void Journey::end_challenge_into(JourneyIntent& intent) {
    if (!prior) return;
    auto saved = *prior;
    prior.reset();
    budget.cancel();
    intent.restore_setup = saved;
    intent.enter_free_ride = true;
    intent.clear_practice = true;
    intent.reset_traffic = true;
}

JourneyIntent Journey::end_challenge() {
    JourneyIntent intent;
    end_challenge_into(intent);
    return intent;
}

void Journey::stage_challenge_into(const BudgetLaunch& launch, const Setup& current,
                                   const BudgetContext& ctx, const Rider& rider, int countdown,
                                   JourneyIntent& intent) {
    if (launch.vehicle != current.vehicle) {
        budget.cancel();
        intent.toast = "请先换到挑战指定的车型";
        return;
    }
    Setup saved = current;
    if (phone.active()) {
        phone.suspend();
        if (original_weather) {
            saved.rain = *original_weather;
            original_weather.reset();
        }
        save_day_into(intent);
    }
    prior = saved;
    DrivingTuning tuning = current.tuning;
    if (launch.tuning) {
        tuning = *launch.tuning;
    } else {
        // Imported solo challenges only encode five parts.
        tuning.assembly.reset();
        tuning.rear_tyre.clear();
        tuning.front_brake_share = tuning.drive_ratio = 0;
    }
    result.clear();
    const std::string key = online_race ? friends.environment().record_key() : (launch.rain ? "rain" : "day");
    intent.start_challenge = JourneyIntent::ChallengeStart{
        launch.route, launch.vehicle, launch.parts, launch.budget, launch.rain,
        launch.traffic, tuning, key, countdown};
    intent.reset_traffic = true;
    transition(Closed, ctx, rider, intent);
    intent.unpause = true;
    if (!online_race) intent.toast = "挑战开始，成绩单独记录";
}

JourneyIntent Journey::stage_challenge(const BudgetLaunch& launch, const Setup& current,
                                       const BudgetContext& ctx, const Rider& rider, int countdown) {
    JourneyIntent intent;
    stage_challenge_into(launch, current, ctx, rider, countdown, intent);
    return intent;
}

void Journey::apply_venue_into(const VenueOutcome& outcome, const BudgetContext& ctx,
                               const Rider& rider, bool allow_ping, JourneyIntent& intent) {
    if (allow_ping && outcome.purchased) intent.play_ping = true;
    if (outcome.story_dirty) save_day_into(intent);
    if (outcome.open_dialogue) {
        transition(Handset, ctx, rider, intent);
        return;
    }
    if (outcome.action != VenueAction::Stay) transition(Closed, ctx, rider, intent);
    else refresh(ctx, rider);
}

JourneyIntent Journey::close_shop(const BudgetContext& ctx, const Rider& rider) {
    JourneyIntent intent;
    apply_venue_into(venues.leave(phone), ctx, rider, false, intent);
    return intent;
}

void Journey::handle_phone_into(const std::string& command, std::string_view story_place,
                                const BudgetContext& ctx, const Rider& rider, bool current_rain,
                                JourneyIntent& intent) {
    if (command == "map" || command == "story-map") {
        story_map = (command == "story-map");
        auto point = story_map ? story.preview(story_place, ctx.world.campus(), ctx.world.map_revision())
                               : phone.preview();
        if (story_map && !point) {
            story.error("请先前往作品指定的地图。");
            refresh(ctx, rider);
            return;
        }
        transition(Closed, ctx, rider, intent);
        returning = true;
        intent.open_city_map = true;
        intent.map_story_pin = story_map;
        intent.map_focus = point;
    } else if (command == "venues") {
        transition(Places, ctx, rider, intent);
    } else if (command == "whut") {
        transition(Closed, ctx, rider, intent);
        pending_story = true;
        intent.switch_map = "whut";
    } else if (command == "board") {
        transition(Closed, ctx, rider, intent);
        intent.board_bus = true;
    } else if (command == "arcade" || command == "replay") {
        venues.play_arcade(command == "replay");
        transition(Shop, ctx, rider, intent);
    } else if (command == "exit" || command == "close" || command == "start") {
        transition(Closed, ctx, rider, intent);
        if (command == "start") {
            if (!original_weather) original_weather = current_rain;
            intent.set_rain = phone.rain();
            intent.clear_navigation = true;
            intent.relocate = JourneyIntent::Relocate{phone.position(), phone.heading(), true, true};
            intent.reset_camera = true;
            intent.clear_practice = true;
            intent.reset_traffic = true;
            intent.unpause = true;
        } else if (command == "exit" && original_weather) {
            intent.set_rain = *original_weather;
            original_weather.reset();
        }
    } else {
        transition(Handset, ctx, rider, intent);
    }
    if (phone.active() || command == "exit") save_day_into(intent);
}

JourneyIntent Journey::handle_phone(const std::string& command, std::string_view story_place,
                                    const BudgetContext& ctx, const Rider& rider, bool current_rain) {
    JourneyIntent intent;
    handle_phone_into(command, story_place, ctx, rider, current_rain, intent);
    return intent;
}

void Journey::settle_story_into(const std::string& status, double ms,
                                const BudgetContext& ctx, const Rider& rider, JourneyIntent& intent) {
    if (story.task() == "time-trial") end_challenge_into(intent);
    if (story.task() == "courier") intent.leave_activity = true;
    if (story.settle(status, ms)) {
        transition(Workshop, ctx, rider, intent);
        intent.unpause = true;
    }
}

JourneyIntent Journey::settle_story(const std::string& status, double ms,
                                    const BudgetContext& ctx, const Rider& rider) {
    JourneyIntent intent;
    settle_story_into(status, ms, ctx, rider, intent);
    return intent;
}

JourneyIntent Journey::open_workshop(const BudgetContext& ctx, const Rider& rider) {
    JourneyIntent intent;
    transition(Workshop, ctx, rider, intent);
    intent.unpause = true;
    return intent;
}

void Journey::start_story_into(const BudgetContext& ctx, const Rider& rider,
                               const Setup& current_setup,
                               JourneyIntent& intent) {
    const auto& args = story.parameters();
    const bool here = story.map() == ctx.world.campus() &&
        args.at("mapRevision").as_string() == ctx.world.map_revision();
    story.start();
    if (story.task() == "travel") {
        if (here) settle_story_into("completed", 0., ctx, rider, intent);
        else {
            transition(Closed, ctx, rider, intent);
            intent.switch_map = destination(story.map(),args.at("mapRevision").as_string());
        }
    } else if (!here) {
        settle_story_into("failed", 0., ctx, rider, intent);
    } else if (story.task() == "time-trial") {
        const auto budget_cap = args.number_or("budget", 0);
        auto limit = budget_cap == 400 ? BudgetClass::Cap400
                   : budget_cap == 700 ? BudgetClass::Cap700 : BudgetClass::Open;
        auto route = resolve_career_route(args.at("routeCode").as_string(), ctx.world, ctx.courses);
        const auto parts = build_cost(ctx.vehicle, ctx.parts, limit, ctx.tuning);
        if (!route || !parts.valid || (budget_cap && parts.illegal)) {
            settle_story_into("failed", 0., ctx, rider, intent);
            intent.toast = route ? "配装不符合剧情预算" : "这条路线不可用";
            return;
        }
        stage_challenge_into({*route, ctx.vehicle, ctx.parts, ctx.rain, ctx.traffic, limit, ctx.tuning},
                             current_setup, ctx, rider, 360, intent);
    } else if (story.task() == "courier") {
        intent.load_editor = true;
        intent.start_story_courier = args.at("landmarkId").as_string();
    } else if (story.task() == "visit") {
        if (auto saved = story.restore_visit([&](Vec3 p) {
                return ctx.world.safe_to_ride(p.x, p.z, true, false);
            })) {
            intent.relocate = JourneyIntent::Relocate{saved->pos, saved->heading, false, false};
            intent.reset_camera = true;
            intent.clear_practice = true;
            intent.reset_traffic = true;
        }
        intent.load_editor = true;
        intent.clear_navigation = true;
        transition(Closed, ctx, rider, intent);
    }
}

void Journey::pick_studio_into(const std::string& id, const PickInput& in, JourneyIntent& intent) {
    if (screen == Skins) {
        if (id == "import") {
            intent.file_op = {JourneyIntent::FileOp::OpenSkin, {}};
            return;
        }
        if (id == "paste") {
            skins.inspect(in.read_clipboard ? in.read_clipboard() : std::string{});
        } else if (id == "rename") {
            skins.rename(in.read_clipboard ? in.read_clipboard() : std::string{});
        } else if (id == "sheet" && skins.preview()) {
            intent.render_skin_sheet = true;
            return;
        } else {
            skins.select(id);
            const auto& path = skins.latest_export();
            if (!path.empty()) {
                intent.file_op = {id == "export" ? JourneyIntent::FileOp::SaveSkin
                                                 : JourneyIntent::FileOp::SaveSkinText, path};
            }
        }
        refresh(in.budget, in.rider);
        if(!view.page.rows.empty() && (view.page.rows.front().id=="apply" || view.page.rows.front().id=="locks") &&
           (id=="example" || id=="paste" || id=="upgrade" || id=="locks" || id.starts_with("wear:"))) {
            view.focus=0;
            view.reveal=true;
        }
        return;
    }
    if (screen == PlaybackMenu) {
        if (id=="record" && manual_available) {
            if (playback.manual()) {
                intent.toast=playback.end_manual()?"已保存独立回放":"录制未能保存，请检查存储或录制时长";
                refresh(in.budget,in.rider);
            } else if (playback.begin_manual()) {
                transition(Closed,in.budget,in.rider,intent);
                intent.unpause=true;
                intent.toast="正在录制自由骑行，在骑行回放中结束并保存";
            }
            return;
        }
        if (id == "import" || id == "import-legacy") {
            using Op = JourneyIntent::FileOp;
            intent.file_op = {id=="import"?Op::OpenPlayback:Op::OpenLegacyRide, {}};
            return;
        }
        if (id.starts_with("share:")) {
            const auto source = playback.share_path(id.substr(6));
            if (!source.empty()) intent.file_op = {JourneyIntent::FileOp::SavePlayback, source};
            else intent.toast="找不到回放文件，请重新打开回放库";
            return;
        }
        if (playback.open(id)) {
            transition(Closed, in.budget, in.rider, intent);
            intent.reset_camera = true;
            intent.unpause = true;
        }
    }
}

JourneyIntent Journey::open_garage(const BudgetContext& ctx, const Rider& rider, int focus) {
    JourneyIntent intent;
    if (screen != Challenge && screen != Room) return intent;
    if (screen == Challenge) intent.garage_rival = budget.comparison(ctx);
    garage_origin = ReturnPoint{screen, focus, view.sheet, view.key_focus, view.scroll};
    transition(Closed, ctx, rider, intent);
    intent.toggle_garage = intent.invalidate_nav = true;
    return intent;
}

void Journey::return_from_garage(const BudgetContext& ctx, const Rider& rider) {
    if (!garage_origin) return;
    const auto origin = *garage_origin;
    garage_origin.reset();
    restore_view(origin, ctx, rider);
}

void Journey::restore_view(ReturnPoint origin, const BudgetContext& ctx, const Rider& rider) {
    show(origin.screen);
    view.focus = origin.focus;
    view.sheet = origin.sheet;
    view.key_focus = origin.key_focus;
    view.scroll = origin.scroll;
    refresh(ctx, rider);
    view.reveal = true;
}

JourneyIntent Journey::pick(int index, const PickInput& in) {
    const auto& rows = view.page.rows;
    if (index < 0 || index >= int(rows.size()) || !rows[index].enabled ||
        index >= int(view.sheets.size()) || view.sheets[index] != view.sheet) return {};
    const std::string id = rows[index].id;
    JourneyIntent intent;
    intent.invalidate_nav = true;

    if (screen == Skins || screen == PlaybackMenu) {
        pick_studio_into(id, in, intent);
        return intent;
    }
    if ((screen == Room || screen == Challenge) && id == "garage")
        return open_garage(in.budget, in.rider, index);
    if ((screen == Room || screen == Challenge) && id == "route") {
        if (screen == Challenge || friends.can_pick_route()) intent.route_focus = index;
        else intent.toast = "当前房间暂时不能更换路线";
        return intent;
    }
    if (screen == Room) {
        if (id == "vehicle") {
            intent.toggle_vehicle = true;
            intent.reopen_room = true;
            return intent;
        }
        if ((id == "cruise" || id == "meet") && !friends.racing()) {
            transition(Closed, in.budget, in.rider, intent);
            intent.unpause = true;
            if (id == "cruise") return intent;
            for (const auto& host : friends.poses()) {
                if (host.seat != 0 || host.pose_age_ms > 650) continue;
                for (double back : {3., 1.5, 0.}) {
                    const auto x = host.position.x - back * std::cos(host.heading);
                    const auto z = host.position.z - back * std::sin(host.heading);
                    if (!in.budget.world.in_bounds(x, z) || !in.budget.world.safe_to_ride(x, z, false, true)) continue;
                    const double y = in.budget.world.ride_elevation(x, z) + in.spawn_y;
                    if (std::abs(y - host.position.y) > 2) continue;
                    intent.relocate = JourneyIntent::Relocate{{x, y, z}, host.heading, false, false};
                    intent.reset_camera = true;
                    intent.clear_practice = true;
                    intent.reset_traffic = true;
                    intent.toast = "已在房主附近集合";
                    return intent;
                }
            }
            intent.toast = "暂时没有安全集合点，请等房主回到路面";
            return intent;
        }
        std::string invitation;
        if (id == "copy") {
            if (!in.write_clipboard || !in.write_clipboard(friends.invite())) {
                intent.toast = "无法复制，请手动分享完整邀请";
                return intent;
            }
        }
        if (id == "preview-invite" || id == "custom" || id == "import")
            invitation = in.read_clipboard ? in.read_clipboard() : std::string{};
        if (id == "maps") {
            friends.show_maps(in.map_catalog);
        } else {
            const bool cancel = friends.loading_map() && id == "leave";
            friends.select(id, in.budget, std::move(invitation));
            if (cancel) intent.cancel_map_load = true;
        }
        if (id == "cloak") {
            transition(Closed, in.budget, in.rider, intent);
        } else if (friends.active() && id != "host" && id != "join" && id != "ask-leave" && id != "back" && id != "maps") {
            refresh(in.budget, in.rider);
            view.reveal = true;
        } else {
            transition(Room, in.budget, in.rider, intent);
        }
    } else if (screen == Workshop) {
        if (id == "install") {
            intent.install_story = true;
            return intent;
        }
        if (id == "place" || id.starts_with("place:")) {
            handle_phone_into("story-map", id, in.budget, in.rider, in.current_setup.rain, intent);
            return intent;
        }
        const auto reply = story.choose(id);
        if (reply == "start") start_story_into(in.budget, in.rider, in.current_setup, intent);
        else if (reply == "close") transition(Closed, in.budget, in.rider, intent);
        else {
            transition(Workshop, in.budget, in.rider, intent);
            intent.unpause = true;
        }
    } else if (screen == Handset && id == "workshop") {
        if (!story.playing()) story.browse(in.save_root);
        else story.resume();
        transition(Workshop, in.budget, in.rider, intent);
        intent.unpause = true;
    } else if (screen == Handset && id == "continue") {
        story.resume();
        transition(Workshop, in.budget, in.rider, intent);
        intent.unpause = true;
    } else if (screen == Challenge) {
        if (id.starts_with("split:")) {
            auto& row=view.page.rows[index];
            const auto line=row.detail.find('\n');
            if (line==std::string::npos) row.detail+="\n"+row.stamp;
            else row.detail.resize(line);
            view.focus=index;
            view.reveal=true;
        } else if(id=="open-document") intent.file_op.kind=JourneyIntent::FileOp::OpenChallenge;
        else if(id=="save-document") intent.file_op.kind=JourneyIntent::FileOp::SaveChallenge;
        else if(id=="share-document") intent.file_op.kind=JourneyIntent::FileOp::ShareChallenge;
        else if (auto launch = budget.select(id, in.budget)) {
            stage_challenge_into(*launch, in.current_setup, in.budget, in.rider, 360, intent);
        } else {
            transition(Challenge, in.budget, in.rider, intent);
        }
    } else if (screen == Places) {
        intent.navigate_venue_id = id;
    } else if (screen == Shop) {
        apply_venue_into(venues.choose(id, phone, free_minute), in.budget, in.rider, true, intent);
    } else {
        if ((id == "start" || id == "trial" || id == "whut") && story.playing()) story.pause();
        handle_phone_into(phone.select(id), {}, in.budget, in.rider, in.current_setup.rain, intent);
    }
    return intent;
}

JourneyIntent Journey::update_frame(const FrameInput& in) {
    JourneyIntent intent;
    std::optional<BudgetContext> refreshed;
    const BudgetContext* ctx = &in.budget;

    // Pump the nonblocking listener and every participant even while a page is open.
    // Only an accepted launch owns the saved solo setup.
    friends.set_skin(skins.active());
    if (friends.loading_map() && !in.map_loading) {
        if (in.on_map_loaded_refresh_routes) {
            refreshed.emplace(in.on_map_loaded_refresh_routes());
            ctx = &*refreshed;
        }
        friends.map_loaded(*ctx);
        intent.dismiss_ui = true;
        transition(Room, *ctx, in.rider, intent);
    }
    const bool was_loading = friends.loading_map();
    if (friends.needs_update()) friends.update(*ctx, in.rider, in.time_trial);
    if (was_loading && !friends.loading_map()) intent.cancel_map_load = true;
    if (auto target = friends.begin_map_load(); !target.empty()) {
        intent.dismiss_ui = true;
        transition(Room, *ctx, in.rider, intent);
        intent.switch_map = std::move(target);
    }
    if (auto launch = friends.take_launch()) {
        if (!in.free_ride || story.running() || prior || launch->setup.vehicle != in.current_setup.vehicle) {
            friends.leave();
            intent.toast = "当前无法参加比赛，已离开房间";
        } else {
            intent.dismiss_ui = true;
            online_race = true;
            online_prior_mode = in.ride_mode;
            if (launch->mode) intent.set_ride_mode = *launch->mode;
            stage_challenge_into(launch->setup, in.current_setup, *ctx, in.rider, launch->countdown_ticks, intent);
        }
    }
    if (online_race && !friends.racing()) {
        const auto chase = friends.chase_result();
        playback.finish_chase(chase.round, chase.hunter, chase.me, chase.results, chase.caption);
        online_race = false;
        intent.set_ride_mode = online_prior_mode;
        end_challenge_into(intent);
        intent.dismiss_ui = true;
        intent.unpause = true;
        transition(Room, *ctx, in.rider, intent);
    }
    if (friends.changed() && screen == Room) {
        // A clock tick must not cancel a held button. Invalidate when the actions change.
        auto previous=std::move(view.page);
        refresh(*ctx, in.rider);
        const auto& now=view.page;
        if(previous.title!=now.title || !std::equal(previous.rows.begin(),previous.rows.end(),
                now.rows.begin(),now.rows.end(),[](const auto& a,const auto& b) {
                    return a.id==b.id && a.enabled==b.enabled && a.title==b.title;
                })) intent.invalidate_nav=true;
    }
    if (screen==Skins && skins.expire_confirmation()) refresh(*ctx,in.rider);

    if (story.task() == "travel" && !in.map_loading) {
        const bool arrived = story.map() == ctx->world.campus() &&
            story.parameters().at("mapRevision").as_string() == ctx->world.map_revision();
        settle_story_into(arrived ? "completed" : (in.map_load_cancelled ? "cancelled" : "failed"),
                          0., *ctx, in.rider, intent);
    }
    if (story.task() == "time-trial" && in.time_trial.phase() == TrialPhase::Finished && in.time_trial.last_record()) {
        settle_story_into("completed", in.time_trial.last_record()->time_ms, *ctx, in.rider, intent);
    }
    if (story.task() == "courier" && in.activity_ended) {
        settle_story_into(in.activity_delivered ? "completed" : "failed",
                          in.activity_elapsed_ms, *ctx, in.rider, intent);
    }
    if (pending_story && !in.map_loading && ctx->world.campus() != "whut") {
        pending_story = false;
    }
    if (pending_story && ctx->world.campus() == "whut") {
        pending_story = false;
        phone.open(true);
        transition(Handset, *ctx, in.rider, intent);
    }
    if (screen == Shop && venues.id() == "dila-dx") {
        const double before = venues.arcade_time();
        const bool second = venues.arcade_replay();
        const auto outcome = venues.tick(in.window_hidden ? 0. : in.frame_dt, phone, free_minute);
        arcade::cues(second, before, venues.arcade_time(), [&](bool message) {
            intent.arcade_cues.push_back(message);
        });
        if (outcome.action != VenueAction::Stay) apply_venue_into(outcome, *ctx, in.rider, false, intent);
        else refresh(*ctx, in.rider);
    }
    return intent;
}

} // namespace forzero
