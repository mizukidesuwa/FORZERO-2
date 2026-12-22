// Build once for both the shadow map and colour pass. Preserve a separate
// upload buffer for each rider so a later steering pose cannot overwrite it.
struct PeerPart {
    SDL_GPUBuffer *vb, *ib;
    std::uint32_t count;
    Mat4 model;
    bool cull;
    const float* paint;
};
std::vector<PeerPart> peer_parts;
if (street && !street->riders.empty()) {
    peer_parts.reserve(8 * street->riders.size());
    auto* upload = per_stage ? SDL_AcquireGPUCommandBuffer(device_) : cmd;
    auto* copy = SDL_BeginGPUCopyPass(upload);
    for (size_t i = 0; i < street->riders.size() && i < std::size(peers_); ++i) {
        const auto& peer = street->riders[i];
        const bool moto = peer.vehicle == VehicleId::Trail && has_trail_pack_;
        const auto& pack = moto ? trail_meshes_ : bike_meshes_;
        const auto& pivot = moto ? trail_pivot_ : bike_pivot_;
        const auto& rear = moto ? trail_rear_ : bike_rear_;
        const double angle = -(moto ? .25 : .253) * peer.steering;
        const double spin_angle = -peer.travel / (moto ? trail_tyre_radius_ : bike_tyre_radius_);
        const auto pose=recorded_rider(peer);
        const auto model=ride_transform(pose,moto);
        Mat4 chassis=model, swing=model;
        const auto& m=peer.motion;
        if (moto) compute_trail_suspension(model,m.front,m.rear,chassis,swing);
        const double support=moto?recorded_support(m):0.;
        const auto body=moto?mat4_multiply(chassis,trail_support_pitch(-support)):model;
        const auto bar = mat4_placement(pivot, 0., angle, 0.);
        const auto handle = mat4_multiply(bar,mat4_placement({-pivot.x,-pivot.y,-pivot.z}));
        const auto hub = mat4_transform_point(handle, moto ? trail_front_ : bike_front_);
        const bool wearing=peer.skin && (moto?peer.skin->trail:peer.skin->bike);
        RiderLimbsMesh skin;
        if (wearing) build_skin_mesh(skin,*peer.skin,pose,handle,moto,support);
        const auto& mesh = wearing ? skin : moto ? ghost_limbs_builder_.build_trail(handle,support)
                                : ghost_limbs_builder_.build(pose,handle);
        auto emit = [&](const char* name, const Mat4& transform, bool paint = false) {
            if (auto it=pack.find(name); it!=pack.end()) {
                const auto& part = it->second;
                peer_parts.push_back({part.vertex_buffer,part.index_buffer,part.index_count,
                                      transform,part.back_cull,paint ? peer.paint : nullptr});
            }
        };
        emit(moto ? "trail_frame" : "bike_frame",chassis,true);
        if (!wearing) {
            if (moto) {
                const int foot=static_cast<int>(std::ceil(clamp(m.foot,0.,1.)*5));
                emit(("trail_rider_"+std::to_string(foot)).c_str(),body);
            } else emit("bike_body",mat4_multiply(model,mesh.body_pose));
        }
        emit(moto ? "trail_steering" : "bike_steering",mat4_multiply(chassis,bar));
        emit(moto ? "trail_fork_lower" : "bike_fork_lower",mat4_multiply(model,bar),true);
        if (moto) emit("trail_swing",swing);
        const auto wheel=moto ? "trail_wheel" : "bike_wheel";
        emit(wheel,mat4_multiply(model,mat4_placement(rear,0.,0.,spin_angle)));
        emit(wheel,mat4_multiply(model,mat4_placement(hub,0.,angle,spin_angle)));
        auto& b=peers_[i];
        const auto lv=std::uint32_t(mesh.vertices.size()*sizeof(float));
        const auto li=std::uint32_t(mesh.indices.size()*sizeof(std::uint32_t));
        if (!lv || !li) continue;
        ensure_dyn_mesh_buffers(b.vb,b.ib,b.tb,b.vc,b.ic,b.tc,lv,li);
        auto* target=static_cast<char*>(SDL_MapGPUTransferBuffer(device_,b.tb,true));
        if (!target) continue;
        std::memcpy(target,mesh.vertices.data(),lv);
        std::memcpy(target+lv,mesh.indices.data(),li);
        SDL_UnmapGPUTransferBuffer(device_,b.tb);
        SDL_GPUTransferBufferLocation sv{b.tb,0}, si{b.tb,lv};
        SDL_GPUBufferRegion dv{b.vb,0,lv}, di{b.ib,0,li};
        SDL_UploadToGPUBuffer(copy,&sv,&dv,true);
        SDL_UploadToGPUBuffer(copy,&si,&di,true);
        peer_parts.push_back({b.vb,b.ib,std::uint32_t(mesh.indices.size()),body,false,nullptr});
    }
    SDL_EndGPUCopyPass(copy);
    if (per_stage) stats.limbs_upload_ms += submit_and_wait_ms(upload);
}
