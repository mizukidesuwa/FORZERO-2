// Development captures only. No renderer dependency in the offline reader.
void write_lighting_capture(std::filesystem::path path,const std::string& map,
                            const std::string& revision,const CameraFrame& camera,
                            unsigned width,unsigned height,const WeatherPalette& wp,
                            const lighting::Atmosphere& air,const RenderChoice& choice,
                            const SkySample* weather,double seconds,std::uint32_t crc,bool transfer,
                            bool temporal,bool history_reused,bool probe,
                            std::optional<float> reflection_plane) {
    using J=JsonValue;
    auto num=J::make_number;
    auto xyz=[&](Vec3 v){return J::make_array({num(v.x),num(v.y),num(v.z)});};
    auto rgb=[&](const float* v){return xyz({v[0],v[1],v[2]});};
    auto materials=J::make_object();
    for (unsigned id:{0u,2u,3u,4u,5u,10u,13u}) {
        auto r=lighting::response(material_kind(id),wp.wetness);
        materials.set(std::to_string(id),J::make_object({
            {"roughness",num(r.roughness)},{"reflectance",num(r.reflectance)},
            {"diffuse",num(r.diffuse)},{"coat",num(r.coat)}}));
    }
    auto record=J::make_object({
        {"version",num(lighting::version)},{"map",J::make_string(map)},
        {"revision",J::make_string(revision)},{"seconds",num(seconds)},
        {"skyLighting",J::make_bool(choice.sky_lighting && air.status==lighting::Status::Ready)},
        {"surfaceResponse",J::make_bool(choice.surface_response)},
        {"meshCrc",num(crc)},{"transferLighting",J::make_bool(transfer)},
        {"motionFilter",J::make_bool(choice.motion_filter)},
        {"temporal",J::make_bool(temporal)},{"historyReused",J::make_bool(history_reused)},
        {"historyProbe",J::make_bool(temporal && probe)},
        {"reflectionPlane",reflection_plane ? num(*reflection_plane) : J::make_null()},
        {"cloudDrift",J::make_array({num(air.projection[2]),num(air.projection[3])})},
        {"camera",J::make_object({
            {"width",num(width)},{"height",num(height)},{"eye",xyz(camera.eye)},
            {"right",xyz(camera.right)},{"up",xyz(camera.up)},{"back",xyz(camera.back)},
            {"tanHalfX",num(camera.tan_half_fov_x)},{"tanHalfY",num(camera.tan_half_fov_y)},
            {"near",num(camera.near_z)},{"far",num(camera.far_z)}})},
        {"sun",rgb(wp.sun)},{"direct",rgb(wp.sun_color)},{"skyLow",rgb(wp.sky_low)},
        {"skyHigh",rgb(wp.sky_high)},{"fillLow",rgb(wp.fill_low)},{"fillHigh",rgb(wp.fill_high)},
        {"fog",rgb(wp.fog)},{"fogDensity",num(wp.fog_density)},{"extinction",num(air.extinction)},
        {"exposure",num(wp.exposure)},{"wetness",num(wp.wetness)},
        {"materials",std::move(materials)}});
    if (weather) {
        record.set("minute",num(weather->minute));
        record.set("cloud",num(weather->cloud));
        record.set("mist",num(weather->mist));
        record.set("rain",num(weather->rain));
        record.set("wind",J::make_array({num(weather->wind.x),num(weather->wind.z)}));
        record.set("meanWind",J::make_array({num(weather->cloud_wind.x),num(weather->cloud_wind.z)}));
    }
    std::ofstream out(path.replace_extension(".lighting.json"),std::ios::binary);
    out<<to_json_string(record)<<'\n';
    out.close();
    if (!out) throw std::runtime_error("Failed to write lighting reference parameters");
}
