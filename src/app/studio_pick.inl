if (journey.screen==Journey::Skins) {
    using Type=DocumentTransfer::Type;
    auto share=[&](Type type,fs::path file) {
        files.save(type,[file=std::move(file)](const auto& path){fs::copy_file(file,path);},"已另存文件");
    };
    if(id=="import") {
        files.open(Type::Skin,{},[&](const auto& path){journey.skins.import_file(path);});
        return;
    }
    if(id=="paste") journey.skins.inspect(read_clipboard());
    else if(id=="rename") journey.skins.rename(read_clipboard());
    else if(id=="sheet" && journey.skins.preview()) {
        const auto skin=journey.skins.preview();
        const bool trail=skin->trail && (!skin->bike || rider.vehicle==VehicleId::Trail);
        const auto file=journey.skins.sheet_path(trail);
        std::error_code ec;
        fs::create_directories(file.parent_path(),ec);
        bool ok=false;
        if(!ec && !file.empty()) {
            const bool styled=styles_ready && !style_pack.key.empty() && rider.vehicle==VehicleId::Bike && !trail;
            auto image=render_skin_sheet(*skin,trail,trail?&trail_pack:styled?&style_pack.model:&meshes,
                                         styled?style_pack.grip:Vec3{.43,1.052,.238});
            auto* sheet=SDL_CreateSurfaceFrom(3*skin_tile,2*skin_tile,SDL_PIXELFORMAT_RGBA32,image.data(),12*skin_tile);
            if(sheet) {
                const auto utf8=file.u8string();
                ok=SDL_SavePNG(sheet,reinterpret_cast<const char*>(utf8.c_str()));
                SDL_DestroySurface(sheet);
            }
        }
        journey.skins.sheet_result(ok);
        if(ok) share(Type::Sheet,file);
    } else {
        journey.skins.select(id);
        const auto& path=journey.skins.latest_export();
        if(!path.empty()) share(id=="export"?Type::Skin:Type::Text,path);
    }
    journey.refresh(budget_context(),rider);
    return;
}
if (journey.screen==Journey::PlaybackMenu) {
    if(id=="import") {
        files.open(DocumentTransfer::Type::Playback,{},[&](const auto& path){pb.import_file(path,*world);});
        return;
    }
    if(id.starts_with("share:")) {
        const auto source=pb.share_path(id.substr(6));
        if(!source.empty()) files.save(DocumentTransfer::Type::Playback,
            [source](const auto& path){fs::copy_file(source,path);},"已导出回放");
        return;
    }
    if (journey.playback.open(id)) {
        journey_screen(Journey::Closed);
        camera.reset();
        paused=false;
    }
    return;
}
