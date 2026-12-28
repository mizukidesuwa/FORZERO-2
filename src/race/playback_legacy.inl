// Private to Playback. The archive is only a source of presentation tracks.
// No profile, ranking, workshop, or installed skin is changed by a file drop.
namespace {
PlaybackRecord archived_ride(const J& file,MapWorldQuery& world) {
    require(file.at("format").as_string()=="litchi-ghost" && file.at("version").as_number()==1);
    const auto& course=file.at("course");
    // Only legacy presentation tracks can cross a declared terrain change.
    // Validate the course and every recorded coordinate. Challenge, ranking
    // and native replay revision checks are intentionally independent.
    const auto* map=official_map(world.campus(),world.map_revision());
    const auto source=course.string_or("mapRevision","");
    const bool historical=map && !source.empty() && source==map->previous_ghost_revision;
    const auto& rider=file.at("rider");
    const auto& run=file.at("run");
    const auto& times=run.at("splits").as_array();
    const auto& name=rider.at("name").as_string();
    require(!name.empty() && name.size()<=192);
    const auto matched=RouteStore::match_archived_course(course,times.size(),world);
    require(matched.has_value());
    PlaybackRecord rec;
    rec.title=name+"  "+matched->title;
    if(historical) rec.title+="  ["+source+"]";
    rec.revision=world.map_revision();
    rec.finish="已完赛";
    const auto& vehicle=rider.at("vehicle").as_string();
    require(vehicle=="bike" || vehicle=="trail");
    rec.vehicle=parse_vehicle_id(vehicle);
    rec.paint=rider.string_or("paint","classic");
    rec.look=read_style(rider);
    if (auto bike=rider.find("bike")) {
        rec.parts.tyres=bike->string_or("tyres","stock");
        rec.parts.frame=bike->string_or("frame","stock");
    }
    if (auto skin=rider.find("skinSpec")) {
        const auto parsed=parse_skin(to_json_string(*skin));
        require(rider.string_or("skinSpecHash",parsed->hash)==parsed->hash &&
                rider.string_or("skinId",parsed->id)==parsed->id);
        rec.skin=parsed;
    }
    const double ms=run.at("time").as_number();
    require(ms>0 && ms<=1e9);
    auto& track=rec.main;
    for (const auto& time:times) {
        const double t=time.as_number();
        require(t>=0 && t<=ms && (track.splits.empty() || t>track.splits.back()));
        track.splits.push_back(t);
    }
    require(ms-track.splits.back()<=1);
    track.splits.back()=ms;
    const auto& frames=run.at("samples").as_array();
    require(frames.size()>=2 && frames.size()<=max_frames);
    for (const auto& frame:frames) {
        const auto& a=frame.as_array();
        require(a.size()==8);
        auto d=[&](int i){double x=a[i].as_number();require(std::isfinite(x));return x;};
        Frame f{};
        f.ms=d(0);
        require(track.frames.empty() || f.ms>track.duration());
        const double x=d(1), height=d(2), z=d(3);
        if(historical) {
            const auto& box=map->changed_ground;
            require(x<box.west || x>box.east || z<box.north || z>box.south);
        }
        f.heading=d(4); f.speed=d(5); f.travel=d(6); f.steering=d(7);
        require(std::abs(height)<=40 && std::abs(f.heading)<=kPi+.01 && std::abs(f.speed)<=50 &&
                std::abs(f.travel)<=ms*.05+10 && std::abs(f.steering)<=1.01 && world.in_bounds(x,z));
        // 6.x permits the final packed timestamp to differ by one millisecond.
        if (&frame==&frames.back()) { require(std::abs(f.ms-ms)<=1); f.ms=ms; }
        require(f.ms<=ms && (track.frames.empty()?f.ms==0:f.ms>track.duration()));
        f.position={x,std::floor((world.ride_elevation(x,z)+height)*1000+.5)/1000,z};
        f.scene=f.traffic=f.ms*.001;
        f.disconnected=!track.frames.empty() && jump(track.frames.back(),f);
        track.frames.push_back(f);
    }
    return rec;
}
}

void Playback::import_file(const fs::path& path,MapWorldQuery& world) {
    if(active()) return;
    try {
        require(campus_==world.campus() && revision_==world.map_revision());
        if(path.extension()==".jsonl") {
            auto file=read_playback(path);
            require(file.campus==campus_ && file.record.revision==revision_);
            restore_traffic(file,campus_,revision_);
            imported_.clear();
            imported_.push_back(std::move(file.record));
            warning_="已载入友人回放。换图后需重新载入。";
            return;
        }
        if (auto local=installed_map(campus_,revision_)) require(local->schema<3);
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        require(in && in.tellg()>0 && in.tellg()<=10000000);
        std::string text(size_t(in.tellg()),'\0');
        in.seekg(0);
        require(bool(in.read(text.data(),text.size())));
        const auto file=parse_json(text);
        const auto& format=file.at("format").as_string();
        std::vector<PlaybackRecord> records;
        size_t skipped=0;
        if(format=="forzero-6-save" || format=="litchi-save") {
            require(file.at("version").as_number()==1);
            for(const auto& entry:file.at("friends").as_array()) {
                try {
                    const auto& data=entry.at("replay").as_string();
                    require(data.size()<=2200000);
                    records.push_back(archived_ride(parse_json(data),world));
                } catch (const std::exception&) { ++skipped; }
            }
        } else {
            require(text.size()<=2200000);
            records.push_back(archived_ride(file,world));
        }
        require(!records.empty());
        imported_=std::move(records);
        warning_="本次载入 "+std::to_string(imported_.size())+" 场友人回放";
        if(skipped) warning_+="，跳过 "+std::to_string(skipped)+" 场不匹配的记录";
        warning_+="。换图后需重新载入。";
    } catch (const std::exception&) {
        warning_="未找到可用的友人回放。请检查地图版本、赛道、车型和轨迹。";
    }
}
