struct TemporalUBO {
    Mat4 previous;
    float eye[4], right[4], up[4], forward[4];
    view_history::Mask moving;
};

// Project all eight corners, clipping edges where they intersect the near
// plane. A centre behind the camera can still have a visible wheel or lamp.
void mask_actor(view_history::Mask& mask, const Mat4& vp, Vec3 lo, Vec3 hi,
                float padding) {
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
    mask.cover(minX-padding,minY-padding,maxX+padding,maxY+padding);
}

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
