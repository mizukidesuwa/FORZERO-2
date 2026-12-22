// Simulation for the campus story. The handset only presents the resulting scenes.
bool Day::step(double dt, double speed, double travel, bool bus) {
    if (!scene.empty()) return true;
    const double before=minute;
    elapsed+=dt;
    minute=advance(minute,dt,attended());
    agenda();
    const Road* e=mission();
    double moved_m=meter<0 ? 0 : std::max(0.,travel-meter);
    meter=travel;
    if (delivering) {
        const auto dest=drop_off();
        const bool reached=!bus && distance(pos,dest)<=7.8 && std::abs(pos.y-dest.y)<3;
        const bool on_time=dt<=food_left;
        food_left=std::max(0.,food_left-dt);
        if (reached || food_left==0) {
            bool ok=reached && on_time;
            if (ok) done["favour"]=day;
            timeline.finish("lunch",ok?Outcome::Completed:Outcome::Failed);
            delivering=false;
            if (task=="food") task.clear();
            // The bus still advances even when the delivery has expired.
            if (bus) deferred_food=true;
            else scene=ok?"thanks":"cold";
        }
    }
    if (bus) {
        aboard=true;
        arrival.reset();
        class_stop.reset();
        meeting_stop.reset();
        friend_stop.reset();
        if (e && (e->mode=="slow" || e->mode=="sprint")) over=true;
        return false;
    }
    if (aboard) {
        if (e && e->mode=="shuttle") boarded=range(e->target)<=22;
        aboard=false;
        moved_m=0;
    }
    if (deferred_food) { deferred_food=false; scene="cold"; }
    if (task=="lesson" && !morning()) task.clear();
    if (const auto* stop=outing().present(minute)) {
        friend_stop.observe(stop->place,range(stop->place)<=10,speed,dt);
    } else friend_stop.reset();
    if (e && e->mode=="slow" && speed>6.5) over=true;
    if (e && !e->via.empty() && range(e->via)<10) via=true;
    if (!e && !delivering) messages(goal().empty() || range(goal())>17 ? moved_m : 0);
    else if (!box.id.empty()) messages(0);

    // Attendance and meetings can happen even when another destination is pinned.
    if (class_stop.held==0) class_stop_at=before;
    if (morning() && class_stop.observe(cal.lesson.node,range(cal.lesson.node)<=10,speed,dt)) {
        late=class_stop_at>485;
        done["class"]=day;
        if (task=="lesson") task.clear();
        if (scene.empty()) scene=cal.cancelled?"closed":late?"late":"here";
    }

    const auto venue=moved()?"teach4":"horse";
    const bool onsite=cal.meeting!="none" && cal.meeting!="online" && !completed("notice") &&
                      !reached_cancelled_meeting() && minute>=875 && minute<1020;
    if (meeting_stop.observe(venue,onsite && range(venue)<=10,speed,dt)) {
        finish_meeting();
        if (task==venue) task.clear();
        if (scene.empty()) scene=cal.meeting=="cancel"?"cancel":"minutes";
    }
    if (e) {
        const bool waiting=(e->mode=="shuttle" && !boarded) || (!e->via.empty() && !via);
        const bool inside=!waiting && (range(e->target)<=10 || (e->target=="canteen" && nearby("canteen")<=10));
        const bool missed=e->mode=="sprint" && seconds_left(*e)<0;
        if (missed || activity_stop.observe(e->id,inside,speed,dt,e->mode=="stay"?4.:.65)) {
            bool ok=!over && !missed;
            (ok?done:skipped)[event]=day;
            timeline.finish(event,ok?Outcome::Completed:Outcome::Failed);
            report=event;
            event.clear();
            activity_stop.reset();
            if (scene.empty() || scene=="here" || scene=="late") scene="report";
        }
    }
    if (scene.empty() && !task.empty() && task!="food" && task!="lesson" && task!="outing") {
        bool mall=task=="mall";
        if (arrival.observe(task,range(task)<=(mall?6.:10.),speed,dt)) {
            if (mall) { visiting=true; scene="game"; }
            else if (task=="horse" && moved()) scene="changed";
            else if (task=="library") scene="study";
            else if (task=="dorm") scene=minute<1380?"sleep":"summary";
            if (!scene.empty()) { task.clear(); arrival.reset(); }
        }
    }
    if (!scene.empty()) agenda();
    return !scene.empty();
}
