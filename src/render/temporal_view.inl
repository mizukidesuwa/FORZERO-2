struct TemporalUBO {
    Mat4 previous;
    float eye[4], right[4], up[4], forward[4];
    view_history::Mask moving;
};

// Project all eight corners, clipping edges where they intersect the near
// plane. A centre behind the camera can still have a visible wheel or lamp.
std::array<float,4> actor_rect(const Mat4& vp,Vec3 lo,Vec3 hi) {
    struct Point { float x,y,w; };
    Point corners[8];
    float minX=2,minY=2,maxX=-1,maxY=-1;
    auto include=[&](Point p) {
        float x=.5f+.5f*p.x/p.w, y=.5f-.5f*p.y/p.w;
        minX=std::min(x,minX); maxX=std::max(x,maxX);
        minY=std::min(y,minY); maxY=std::max(y,maxY);
    };
    constexpr float near=.02f;
    auto& m=vp.m;
    for (int i=0;i<8;++i) {
        const float x=float((i&1)?hi.x:lo.x), y=float((i&2)?hi.y:lo.y), z=float((i&4)?hi.z:lo.z);
        auto dot=[&](int k){return x*m[k]+y*m[k+4]+z*m[k+8]+m[k+12];};
        Point p{dot(0),dot(1),dot(3)};
        corners[i]=p;
        if (p.w>=near) include(p);
        for (int bit:{1,2,4}) if(i&bit) {
            const auto q=corners[i^bit];
            if ((q.w>=near)==(p.w>=near)) continue;
            const float t=(near-p.w)/(q.w-p.w);
            include({std::lerp(p.x,q.x,t),std::lerp(p.y,q.y,t),near});
        }
    }
    return {minX,minY,maxX,maxY};
}

void mask_actor(view_history::Mask& mask, const Mat4& vp, Vec3 lo, Vec3 hi,
                float padding) {
    const auto [minX,minY,maxX,maxY]=actor_rect(vp,lo,hi);
    mask.cover(minX-padding,minY-padding,maxX+padding,maxY+padding);
}

#ifdef FORZERO_FSR31
// Restrict shadow lookup to the projected footprint of the rider and bike.
// The previous pose is from the same successful submission as the camera.
struct ShadowMotion {
    std::array<float,16> previous,light;
    std::array<float,4> eye,right,up,forward,origin,sun,shift,directions;
    bool prepare(const gpu::VelocityFrame& vf,const Mat4& vp,const Mat4& light_vp,const float* dir,
                 Vec3 p,double heading,Vec3 old,double old_heading,int width,int height,SDL_Rect& area) {
        const double dx=old.x-p.x,dy=old.y-p.y,dz=old.z-p.z,turn=old_heading-heading;
        if (dx*dx+dy*dy+dz*dz>4. || std::cos(turn)<.9) return false;
        const double x=-2.3*dir[0]/dir[1],z=-2.3*dir[2]/dir[1];
        auto [l,t,r,b]=actor_rect(vp,
            {p.x-1.5+std::min(0.,x),p.y-.4,p.z-1.5+std::min(0.,z)},
            {p.x+1.5+std::max(0.,x),p.y+.4,p.z+1.5+std::max(0.,z)});
        // Intersect the existing scissor with the swept box in rider space.
        // The fine filter reaches at most sqrt(2)*2.5 texels (<9 cm) beyond
        // its 1.12 x .37 half extents. Also include the 1.25 x .52 coarse box.
        // Receiver height is within .35 m and the blocker is at most 2.1 m up.
        const double c=std::cos(heading),s=std::sin(heading);
        const Mat4 pose{{float(c),0,float(s),0, 0,1,0,0, -float(s),0,float(c),0,
                         float(p.x),float(p.y),float(p.z),1}};
        const double along=-2.56*(c*dir[0]+s*dir[2])/dir[1];
        const double across=-2.56*(c*dir[2]-s*dir[0])/dir[1];
        const auto box=actor_rect(mat4_multiply(vp,pose),
            {-1.26+std::min(0.,along),-.36,-.53+std::min(0.,across)},
            { 1.26+std::max(0.,along), .36, .53+std::max(0.,across)});
        l=std::max(l,box[0]-1.f/width);
        t=std::max(t,box[1]-1.f/height);
        r=std::min(r,box[2]+1.f/width);
        b=std::min(b,box[3]+1.f/height);
        const int left=int(std::clamp(l,0.f,1.f)*width),top=int(std::clamp(t,0.f,1.f)*height);
        area={left,top,int(std::ceil(std::clamp(r,0.f,1.f)*width))-left,
                       int(std::ceil(std::clamp(b,0.f,1.f)*height))-top};
        if (area.w<=0 || area.h<=0) return false;
        auto pack=[](const auto& v,float w) {return std::array<float,4>{v[0],v[1],v[2],w};};
        previous=vf.previous;
        light=light_vp.m;
        eye=pack(vf.eye,1.f/vf.near_z);
        right=pack(vf.right,1.f/vf.far_z);
        up=pack(vf.up,vf.jitter.x);
        forward=pack(vf.forward,vf.jitter.y);
        origin={float(p.x),float(p.y),float(p.z),0};
        sun=pack(dir,353.f-.1f); // near cascade depth span
        shift={float(dx),float(dy),float(dz),0};
        directions={float(c),float(s),float(std::cos(turn)),float(std::sin(turn))};
        return true;
    }
};
#endif

TemporalUBO temporal_parameters(const CameraFrame& camera,const Mat4& previous,bool reuse) {
    auto fill=[](float (&slot)[4],Vec3 v,double scale,double w) {
        slot[0]=float(v.x*scale); slot[1]=float(v.y*scale); slot[2]=float(v.z*scale); slot[3]=float(w);
    };
    TemporalUBO params{};
    params.previous=previous;
    fill(params.eye,camera.eye,1.,reuse?1.:0.);
    fill(params.right,camera.right,camera.tan_half_fov_x,camera.near_z);
    fill(params.up,camera.up,camera.tan_half_fov_y,camera.far_z);
    fill(params.forward,camera.back,-1.,0.);
    return params;
}
