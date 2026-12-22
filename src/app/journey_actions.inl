// Capture the live map by reference. Never retain a route pointer across a refresh.
auto budget_context = [&] {
    const CustomRoute* selected = route_cursor>=0 && route_cursor<int(route_entries.size())
        ? &route_entries[route_cursor].route : nullptr;
    return BudgetContext{*world,prep.courses,selected,active_vehicle,active_parts_ref(),is_rain,time_trial.traffic_density(),driving_tuning,ride_sky};
};
auto journey_screen = [&](Journey::Screen screen) {
    journey.show(screen);
    journey.refresh(budget_context(),rider);
    actions.release_all();
    nav.close();
    toast_text.clear();
};
auto store_day = [&] {
    if (!journey.save()) show_toast("无法保存剧情，原有进度已保留");
};
auto suspend_day = [&] {
    if (!journey.phone.active()) return;
    journey.phone.suspend();
    if (journey.original_weather) is_rain=*journey.original_weather;
    journey.original_weather.reset();
    store_day();
};
auto end_challenge = [&] {
    if (!journey.prior) return;
    auto saved=*journey.prior;
    journey.prior.reset();
    journey.budget.cancel();
    active_vehicle=saved.vehicle;
    active_parts_ref()=saved.parts;
    driving_tuning=saved.tuning;
    budget_class=saved.budget;
    is_rain=saved.rain;
    time_trial.enter_free_ride();
    time_trial.set_vehicle(active_vehicle);
    time_trial.set_traffic_density(saved.density);
    rider.bike=build_tuned_vehicle(active_vehicle,active_parts_ref(),driving_tuning,params.cornering.landing_stability_cap);
    practice.clear_history();
    reset_traffic=true;
};
auto challenge_start = [&](const BudgetLaunch& launch,int countdown=360) {
    if (launch.vehicle!=active_vehicle) { journey.budget.cancel(); show_toast("请先换到挑战指定的车型"); return; }
    suspend_day();
    journey.prior=Journey::Setup{active_vehicle,active_parts_ref(),budget_class,is_rain,time_trial.traffic_density(),driving_tuning};
    if (launch.tuning) driving_tuning=*launch.tuning;
    else {
        // Imported solo challenges only encode five parts.
        driving_tuning.assembly.reset();
        driving_tuning.rear_tyre.clear();
        driving_tuning.front_brake_share=driving_tuning.drive_ratio=0;
    }
    time_trial.set_tuning(driving_tuning);
    journey.result.clear();
    active_parts_ref()=launch.parts;
    budget_class=launch.budget;
    is_rain=launch.rain;
    time_trial.set_vehicle(active_vehicle);
    time_trial.set_traffic_density(launch.traffic);
    time_trial.start_route(launch.route,budget_class,journey.online_race?journey.friends.environment().record_key():is_rain?"rain":"day",active_parts_ref(),countdown,false,true);
    place_rider_at_route_start(rider,camera,params,*world,launch.route,active_parts_ref(),driving_tuning,active_vehicle);
    reset_traffic=true;
    journey_screen(Journey::Closed);
    paused=false;
    if (!journey.online_race) show_toast("挑战开始，成绩单独记录");
};
auto handle_venue = [&](VenueAction reply) {
    if (journey.phone.active()) {
        const bool dialog=journey.phone.venue(reply);
        store_day();
        if (dialog) { journey_screen(Journey::Handset); return; }
    }
    if (reply!=VenueAction::Stay) journey_screen(Journey::Closed);
    else journey.refresh(budget_context(),rider);
};
auto phone_action = [&](const std::string& command,std::string_view story_place={}) {
    auto& phone=journey.phone;
    if (command=="map" || command=="story-map") {
        journey.story_map=command=="story-map";
        auto point=journey.story_map ? journey.story.preview(story_place,
                    world->campus(),world->map_revision()) : phone.preview();
        if (journey.story_map && !point) {
            journey.story.error("请先前往作品指定的地图。");
            journey.refresh(budget_context(),rider);
            return;
        }
        journey_screen(Journey::Closed);
        events.city.open(*world,rider.position);
        if (point) {
            auto& city=events.city;
            double best=1e10;
            for (int i=0;i<int(city.labels.size());++i) {
                auto& label=city.labels[i];
                const double d=std::hypot(label.x-point->x,label.z-point->z);
                if (label.radius>0 && (!journey.story_map || label.kind==CityLabel::Landmark) && d<best) { best=d; city.selected=i; }
            }
            city.center={float(point->x),float(point->z)};
            if (journey.story_map && best>.01) { city.selected=-1; city.pin=city.center; }
            city.zoom=3;
        }
        events.map_open=true;
        journey.returning=true;
    } else if (command=="venues") journey_screen(Journey::Places);
    else if (command=="whut") {
        journey_screen(Journey::Closed);
        journey.pending_story=true;
        request_map_switch("whut");
    } else if (command=="board") {
        journey_screen(Journey::Closed);
        if (!events.bus.command(BusRide::Action,rider.position)) show_toast(events.bus.stops().empty()?"本地图暂无可乘线路":"请先骑到车站附近");
    } else if (command=="arcade" || command=="replay") {
        journey.venues.play_arcade(command=="replay");
        journey_screen(Journey::Shop);
    } else if (command=="exit" || command=="close" || command=="start") {
        journey_screen(Journey::Closed);
        if (command=="start") {
            if (!journey.original_weather) journey.original_weather=is_rain;
            is_rain=phone.rain();
            events.city.clear_destination();
            events.navigation.stop();
            auto p=phone.position();
            p.y=world->ride_elevation(p.x,p.z)+params.course.spawn.y;
            relocate_rider(rider,p,phone.heading(),params);
            if (phone.resume_bus(events.bus)) passenger_pose();
            rider.speed=0;
            camera.reset();
            practice.clear_history();
            reset_traffic=true;
            paused=false;
        } else if (command=="exit" && journey.original_weather) {
            is_rain=*journey.original_weather;
            journey.original_weather.reset();
        }
    } else journey_screen(Journey::Handset);
    if (phone.active() || command=="exit") store_day();
};
auto& story=journey.story;
auto show_story = [&] {
    journey_screen(Journey::Workshop);
    paused=false;
};
auto story_result = [&](const std::string& status,double ms=0.) {
    if (story.task()=="time-trial") end_challenge();
    if (story.task()=="courier") events.leave();
    if (story.settle(status,ms)) show_story();
};
auto story_start = [&] {
    const auto& args=story.parameters();
    const bool here=story.map()==world->campus() && args.at("mapRevision").as_string()==world->map_revision();
    story.start();
    if (story.task()=="travel") {
        if (here) story_result("completed");
        else {
            journey_screen(Journey::Closed);
            request_map_switch(story.map());
        }
    } else if (!here) {
        story_result("failed");
    } else if (story.task()=="time-trial") {
        const auto budget=args.number_or("budget",0);
        auto limit=budget==400?BudgetClass::Cap400:budget==700?BudgetClass::Cap700:applied_budget;
        auto route=resolve_career_route(args.at("routeCode").as_string(),*world,prep.courses);
        const auto parts=build_cost(active_vehicle,active_parts_ref(),limit,driving_tuning);
        if (!route || !parts.valid || (budget && parts.illegal)) {
            story_result("failed");
            show_toast(route?"配装不符合剧情预算":"这条路线不可用");
            return;
        }
        challenge_start({*route,active_vehicle,active_parts_ref(),is_rain,time_trial.traffic_density(),limit,driving_tuning});
    } else if (story.task()=="courier") {
        if (prep.available) prep.load_editor(*world,rider.position);
        if (!events.session.start_courier(*world,rider,journey.story_progress,events.network(prep),
                                          args.at("landmarkId").as_string())) {
            story_result("failed"); return;
        }
        journey_screen(Journey::Closed);
    } else if (story.task()=="visit") {
        if (auto saved=story.restore_visit([&](Vec3 p) { return world->safe_to_ride(p.x,p.z,true,false); })) {
            relocate_rider(rider,saved->pos,saved->heading,params);
            rider.speed=0;
            camera.reset();
            practice.clear_history();
            reset_traffic=true;
        }
        if (prep.available) prep.load_editor(*world,rider.position);
        events.city.clear_destination();
        events.navigation.stop();
        journey_screen(Journey::Closed);
    }
};
auto journey_pick = [&](int index) {
    const auto& rows=journey.view.page.rows;
    if (index<0 || index>=int(rows.size()) || !rows[index].enabled ||
        index>=int(journey.view.sheets.size()) || journey.view.sheets[index]!=journey.view.sheet) return;
    const std::string id=rows[index].id;
    nav.invalidate();
    #include "app/studio_pick.inl"
    if (journey.screen==Journey::Room) {
        if (id=="garage") { journey_screen(Journey::Closed); ui_toggle_garage(); return; }
        if (id=="vehicle") {
            switch_vehicle(active_vehicle==VehicleId::Bike?VehicleId::Trail:VehicleId::Bike);
            journey_screen(Journey::Room);
            return;
        }
        auto& room=journey.friends;
        if ((id=="cruise" || id=="meet") && !room.racing()) {
            journey_screen(Journey::Closed);
            paused=false;
            if (id=="cruise") return;
            for (const auto& host:room.poses()) if (host.seat==0 && host.pose_age_ms<=650) {
                for (double back:{3.,1.5,0.}) {
                    const auto x=host.position.x-back*std::cos(host.heading);
                    const auto z=host.position.z-back*std::sin(host.heading);
                    if(!world->in_bounds(x,z) || !world->safe_to_ride(x,z,false,true)) continue;
                    const double y=world->ride_elevation(x,z)+params.course.spawn.y;
                    if(std::abs(y-host.position.y)>2) continue;
                    relocate_rider(rider,{x,y,z},host.heading,params);
                    rider.speed=0;
                    camera.reset();
                    practice.clear_history();
                    reset_traffic=true;
                    show_toast("已在房主附近集合");
                    return;
                }
            }
            show_toast("暂时没有安全集合点，请等房主回到路面");
            return;
        }
        std::string invitation;
        if (id=="copy") {
            if (verify_friends) friends_check.clipboard=room.invite();
            else if (!SDL_SetClipboardText(room.invite().c_str())) {
                show_toast("无法复制，请手动分享完整邀请");
                return;
            }
        }
        if (id=="join" || id=="custom" || id=="import")
            invitation=verify_friends?friends_check.clipboard:read_clipboard();
        if (id=="maps") {
            FriendsRoom::Maps maps;
            for (const auto& map:catalog) maps.emplace_back(map.id,short_map_label(map.id));
            room.show_maps(std::move(maps));
        } else {
            const bool cancel=room.loading_map() && id=="leave";
            room.select(id,budget_context(),std::move(invitation));
            if (cancel) map_loader.cancel();
        }
        if (id=="cloak") journey_screen(Journey::Closed);
        else if (room.active() && id!="host" && id!="join") {
            journey.refresh(budget_context(),rider);
            journey.view.reveal=true;
        } else journey_screen(Journey::Room);
    } else if (journey.screen==Journey::Workshop) {
        if(id=="install") { storage.story(); return; }
        if(id=="place" || id.starts_with("place:")) {
            phone_action("story-map",id);
            return;
        }
        auto reply=story.choose(id);
        if (reply=="start") story_start();
        else if (reply=="close") journey_screen(Journey::Closed);
        else show_story();
    } else if (journey.screen==Journey::Handset && id=="workshop") {
        if (!story.playing()) story.browse(time_trial.save_root());
        else story.resume();
        show_story();
    } else if (journey.screen==Journey::Handset && id=="continue") {
        story.resume();
        show_story();
    } else if (journey.screen==Journey::Challenge) {
        if (id=="garage") {
            auto comparison=journey.budget.comparison(budget_context());
            journey_screen(Journey::Closed);
            ui_toggle_garage();
            if (comparison) {garage_state.rival=comparison->parts; garage_state.rival_tuning=comparison->tuning;}
            return;
        }
        if (auto launch=journey.budget.select(id,budget_context())) challenge_start(*launch);
        else journey_screen(Journey::Challenge);
    } else if (journey.screen==Journey::Places) {
        auto& city=events.city;
        city.open(*world,rider.position);
        for (int i=0;i<int(city.labels.size());++i) {
            if (city.labels[i].kind!=CityLabel::Venue || city.labels[i].id!=id) continue;
            city.selected=i;
            city.command(CityMap::Navigate);
            events.navigation.stop();
            if (city.destination) {
                if (prep.available) prep.load_editor(*world,rider.position);
                events.navigation.guide_to(rider,*world,events.network(prep),*city.destination);
                audio.play(SoundSlot::Ping);
            }
            journey_screen(Journey::Closed);
            return;
        }
        show_toast("当前地图找不到这个地点");
    } else if (journey.screen==Journey::Shop) {
        const auto before=journey.venues.count(world->campus(),journey.phone.ledger());
        handle_venue(journey.venues.choose(id,journey.minute(),journey.phone.ledger()));
        if (before!=journey.venues.count(world->campus(),journey.phone.ledger())) audio.play(SoundSlot::Ping);
    } else {
        if ((id=="start" || id=="trial" || id=="whut") && story.playing()) story.pause();
        phone_action(journey.phone.select(id));
    }
};
// Pump the nonblocking listener and every participant even while a page is open.
// Only an accepted launch owns the saved solo setup.
{
    auto& room=journey.friends;
    room.set_skin(journey.skins.active());
    if (room.loading_map() && lstate!=AsyncLoadState::Loading) {
        refresh_route_list();
        room.map_loaded(budget_context());
        dismiss();
        journey_screen(Journey::Room);
    }
    const bool was_loading=room.loading_map();
    if(room.needs_update()) room.update(budget_context(),rider,time_trial);
    if (was_loading && !room.loading_map()) map_loader.cancel();
    if (auto target=room.begin_map_load(); !target.empty()) {
        dismiss();
        journey_screen(Journey::Room);
        request_map_switch(target);
    }
    if (auto launch=room.take_launch()) {
        if (!free_ride() || story.running() || journey.prior || launch->setup.vehicle!=active_vehicle) {
            room.leave();
            show_toast("当前无法参加比赛，已离开房间");
        } else {
            dismiss();
            journey.online_race=true;
            journey.online_prior_mode=ride_mode;
            ride_mode=launch->mode.value_or(ride_mode);
            challenge_start(launch->setup,launch->countdown_ticks);
        }
    }
    if (journey.online_race && !room.racing()) {
        const auto chase=room.chase_result();
        pb.finish_chase(chase.round,chase.hunter,chase.me,chase.results,chase.caption);
        journey.online_race=false;
        ride_mode=journey.online_prior_mode;
        end_challenge();
        dismiss();
        paused=false;
        journey_screen(Journey::Room);
    }
    if (room.changed() && journey.screen==Journey::Room) {
        journey.refresh(budget_context(),rider);
        nav.invalidate();
    }
}
if (story.task()=="travel" && lstate!=AsyncLoadState::Loading) {
    const bool arrived=story.map()==world->campus() && story.parameters().at("mapRevision").as_string()==world->map_revision();
    story_result(arrived?"completed":lstate==AsyncLoadState::Cancelled?"cancelled":"failed");
}
if (story.task()=="time-trial" && time_trial.phase()==TrialPhase::Finished && time_trial.last_record())
    story_result("completed",time_trial.last_record()->time_ms);
if (story.task()=="courier" && events.ended())
    story_result(events.session.phase()==ActivityPhase::Delivered?"completed":"failed",events.session.elapsed_ms());
if (journey.pending_story && lstate!=AsyncLoadState::Loading && world->campus()!="whut")
    journey.pending_story=false;
if (journey.pending_story && world->campus()=="whut") {
    journey.pending_story=false;
    journey.phone.open(true);
    journey_screen(Journey::Handset);
}
if (journey.screen==Journey::Shop && journey.venues.id()=="dila-dx") {
    const double before=journey.venues.arcade_time();
    const bool second=journey.venues.arcade_replay();
    const bool hidden=(SDL_GetWindowFlags(window)&(SDL_WINDOW_MINIMIZED|SDL_WINDOW_HIDDEN))!=0;
    auto reply=journey.venues.tick(hidden?0:frame_dt,journey.minute(),journey.phone.ledger());
    arcade::cues(second,before,journey.venues.arcade_time(),[&](bool message){ audio.play_campus(message); });
    if (reply!=VenueAction::Stay) handle_venue(reply);
    else journey.refresh(budget_context(),rider);
}
