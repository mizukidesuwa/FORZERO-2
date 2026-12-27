// This stage uses the same 11-float vertex layout as the street meshes.
void GpuRenderer::set_arcade(const VenueSession* session) {
    arcade_time_=session?session->arcade_time():-1;
    arcade_second_=session && session->arcade_replay();
}

static Mat4 arcade_camera(double t,double aspect,bool replay) {
    Vec3 eye,target;
    double fov;
    const bool end=t>=18.7;
    if(t<4.2||end) {
        const double u=end?(21-t)/(21-18.7):t/4.2,dir=end!=replay?-1:1;
        eye={-3.07+.49*u,1.39+.52*u,dir*(1.93-u*.84)};
        target={.47,1.126,0}; fov=.754;
    } else if(t<9.7) {
        const double u=(t-4.2)/(9.7-4.2);
        eye={-.864+.2*u,2.64+.26*u,1.3-.57*u}; target={.56,1.36,.624}; fov=.826;
    } else if(t<16.4) {
        const double u=(t-9.7)/(16.4-9.7);
        eye={-1.88+.43*u,1.68+.33*u,2.34-.34*u}; target={.54,1.34,.33}; fov=.665;
    } else {
        eye={-.14,1.59,2.04}; target={.19,1.38,.71}; fov=.72;
    }
    const double fit=t<4.2||end?1.4:1.16;
    if(aspect<fit) {
        // The original portrait dolly can travel through the 3.5 m ceiling or
        // the side wall. Keep its framing by widening the lens past that point.
        const double distance=fit/aspect;
        const double room=std::min({distance,(3.32-target.y)/(eye.y-target.y),
            (3.15-std::copysign(target.z,eye.z-target.z))/std::abs(eye.z-target.z),
            (target.x+3.92)/(target.x-eye.x)});
        eye={mix(target.x,eye.x,room),mix(target.y,eye.y,room),mix(target.z,eye.z,room)};
        fov=2*std::atan(std::tan(fov*.5)*distance/room);
    }
    return mat4_multiply(mat4_perspective_zo(fov,aspect,.035,15),mat4_look_at(eye,target));
}

void GpuRenderer::draw_arcade(SDL_GPUCommandBuffer* cmd) {
    if(!arcade_room_.vertex_buffer) {
        std::ifstream file("assets/arcade/dila.bin",std::ios::binary);
        auto read=[&](void* dst,std::size_t bytes) {
            if(!file.read(static_cast<char*>(dst),bytes))throw std::runtime_error("Cannot read assets/arcade/dila.bin");
        };
        char magic[4];
        read(magic,sizeof magic);
        if(std::memcmp(magic,"FDX1",4))throw std::runtime_error("Invalid arcade scene");
        RiderLimbsMesh room;
        for(auto* mesh:{&room,&arcade_torso_,&arcade_head_}) {
            std::uint32_t n[2];
            read(n,sizeof n);
            if(!n[0] || n[0]%11 || n[0]>1000000 || !n[1] || n[1]%3 || n[1]>400000)
                throw std::runtime_error("Invalid arcade mesh");
            mesh->vertices.resize(n[0]); mesh->indices.resize(n[1]);
            read(mesh->vertices.data(),n[0]*4); read(mesh->indices.data(),n[1]*4);
            if(*std::max_element(mesh->indices.begin(),mesh->indices.end())>=n[0]/11)
                throw std::runtime_error("Invalid arcade indices");
        }
        arcade_room_=upload_mesh_buffers("dila",0,room.vertices,room.indices,{},false,false);
    }
    build_arcade_cast(arcade_cast_,arcade_torso_,arcade_head_,rider_skin_.get(),arcade_time_,arcade_second_);
    const auto li=std::uint32_t(arcade_cast_.indices.size()*sizeof(std::uint32_t));
    const gpu::DynamicWrite mesh{&player_mesh_,std::as_bytes(std::span{arcade_cast_.vertices}),
                                 std::as_bytes(std::span{arcade_cast_.indices})};
    dynamic_upload_.record(device_,cmd,{&mesh,1});
    auto* limb_vb_=player_mesh_.vertices();
    auto* limb_ib_=player_mesh_.indices();

    gpu::SurfacePass pass;
    pass.begin(cmd,{post_.targets().tone,post_.targets().depth,{.061f,.056f,.146f,1},1,
                    SDL_GPU_LOADOP_CLEAR,SDL_GPU_STOREOP_DONT_CARE});
    pass.bind(arcade_pipeline_);
    const auto vp=arcade_camera(arcade_time_,double(target_w_)/target_h_,arcade_second_);
    const float time[4]={float(arcade_time_),0,0,0};
    pass.uniforms(vp.m.data(),sizeof vp.m,time,sizeof time);
    pass.draw({arcade_room_.vertex_buffer,arcade_room_.index_buffer},gpu::IndexedDraw{0,arcade_room_.index_count,0});
    pass.draw({limb_vb_,limb_ib_},gpu::IndexedDraw{0,li/4,0});
    pass.end();
}
