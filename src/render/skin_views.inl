// Project the same mesh for HUD and PNG. The sixth view frames the head.
// Angles and fixed clock are from workshop-skin-preview.js.
std::vector<SkinViewPoint> project_skin(const RiderSkin& skin,bool trail,double angle,
                                        double t,bool face,float w,float h,const MeshPack* vehicle,Vec3 grip) {
    Rider pose{};
    pose.steering=.55*std::sin(1.8*t);
    pose.pedal_phase=-t*3.6;
    pose.travel=t*.7;
    auto vec=[](const float* a){return Vec3{a[0],a[1],a[2]};};
    const auto pivot=vehicle?vec(vehicle->pivot):Vec3{.36,1.04,0};
    const double turn=(trail?-.25:-.253)*pose.steering;
    const auto fork=mat4_placement(pivot,0,turn);
    const auto steer=mat4_multiply(fork,mat4_placement(pivot*(-1)));
    RiderLimbsMesh mesh;
    build_skin_mesh(mesh,skin,pose,steer,trail,0,grip);
    if(vehicle && !face) {
        // The steering assembly is pivot-relative. Tyre meshes are hub-relative.
        auto draw=[&](const SubmeshData& sub,const Mat4& placement) {
            const auto start=mesh.vertices.size();
            mesh.vertices.insert(mesh.vertices.end(),sub.vertices.begin(),sub.vertices.end());
            transform_grip(mesh,start,placement);
            for(auto i:sub.indices) mesh.indices.push_back(unsigned(start/11)+i);
        };
        auto append=[&](const char* suffix,const Mat4& placement) {
            if (auto sub=vehicle->find(std::string(trail?"trail_":"bike_")+suffix)) draw(*sub,placement);
        };
        append("frame",mat4_placement({}));
        if(trail) append("swing",mat4_placement({}));
        append("steering",fork);
        append("fork_lower",fork);
        const double spin=-pose.travel/vehicle->tyre_radius;
        const auto front=mat4_transform_point(steer,vec(vehicle->front));
        if (trail) {
            append(vehicle->find("trail_wheel")?"wheel":"rear_wheel",mat4_placement(vec(vehicle->rear),0,0,spin));
            append(vehicle->find("trail_wheel")?"wheel":"front_wheel",mat4_placement(front,0,turn,spin));
        } else visit_bike_hardware([&](const char* name){return vehicle->find(name);},
            [&](const SubmeshData& sub,Vec3 p,double yaw,double phase){draw(sub,mat4_placement(p,0,yaw,phase));},
            vec(vehicle->rear),front,turn,spin,pose.pedal_phase);
    }
    const float co=float(std::cos(angle)),si=float(std::sin(angle));
    using Point=SkinViewPoint;
    std::vector<Point> points;
    points.reserve(mesh.vertices.size()/11);
    float xmin=99,xmax=-99,ymin=99,ymax=-99;
    for(std::size_t k=0;k<mesh.vertices.size();k+=11) {
        const auto* v=mesh.vertices.data()+k;
        const float X=si*v[0]-co*v[2], Z=co*v[0]+si*v[2];
        const float Y=v[1]-.13f*Z;
        float light=.78f+.35f*std::max(0.f,v[4]*.74f+(co*v[3]+si*v[5])*.61f);
        if(v[9]==-17)light+=.32f*v[10];
        points.push_back({X,Y,Z,v[6]*light,v[7]*light,v[8]*light,v[9]==-18?.68f:1.f});
        xmin=std::min(xmin,X);xmax=std::max(xmax,X);
        ymin=std::min(ymin,Y);ymax=std::max(ymax,Y);
    }
    if(face) {
        ymin=ymax-.36f*(ymax-ymin);
        xmin=99; xmax=-99;
        // Use the upper half of the portrait to center the face. A raised
        // tail, shoulder or backpack can span the entire lower half.
        for (const auto& p:points) if(p.y>=(ymin+ymax)*.5f) {xmin=std::min(xmin,p.x);xmax=std::max(xmax,p.x);}
    }
    const float scale=std::min(w/std::max(.01f,xmax-xmin),h/std::max(.01f,ymax-ymin));
    for(auto& p:points) {
        p.x=w*.5f+(p.x-(xmin+xmax)*.5f)*scale;
        p.y=h*.5f-(p.y-(ymin+ymax)*.5f)*scale;
    }
    struct FaceDepth { unsigned offset;float depth; };
    std::vector<FaceDepth> triangles;
    triangles.reserve(mesh.indices.size()/3);
    for(unsigned i=0;i<mesh.indices.size();i+=3) {
        const auto* f=mesh.indices.data()+i;
        triangles.push_back({i,points[f[0]].z+points[f[1]].z+points[f[2]].z});
    }
    std::stable_sort(triangles.begin(),triangles.end(),[](auto a,auto b){return a.depth<b.depth;});
    std::vector<Point> result;
    result.reserve(mesh.indices.size());
    for(auto f:triangles) {
        std::array<Point,8> poly{},next{};
        int n=3;
        for(int k=0;k<3;++k) poly[k]=points[mesh.indices[f.offset+k]];
        if(face) {
            // Clip the enlarged portrait to its viewport, including interpolated tint.
            auto clip=[&](auto distance) {
                int out=0;
                for(int i=0;i<n;i++){
                    auto a=poly[i],b=poly[(i+1)%n];
                    float u=distance(a),v=distance(b);
                    if(u>=0) next[out++]=a;
                    if((u>=0)==(v>=0))continue;
                    float k=u/(u-v);
                    auto m=[&](float x,float y){return x+(y-x)*k;};
                    next[out++]={m(a.x,b.x),m(a.y,b.y),m(a.z,b.z),m(a.r,b.r),m(a.g,b.g),m(a.b,b.b),m(a.a,b.a)};
                }
                n=out; poly=next;
            };
            clip([](Point a){return a.x;}); clip([w](Point a){return w-a.x;});
            clip([](Point a){return a.y;}); clip([h](Point a){return h-a.y;});
        }
        for(int k=2;k<n;++k) result.insert(result.end(),{poly[0],poly[k-1],poly[k]});
    }
    return result;
}

std::vector<std::uint8_t> render_skin_sheet(const RiderSkin& skin,bool trail,const MeshPack* vehicle,Vec3 grip) {
    constexpr int w=3*skin_tile,h=2*skin_tile;
    std::vector<std::uint8_t> image(w*h*4);
    for(int i=0;i<w*h;++i) {
        image[4*i]=42;image[4*i+1]=61;image[4*i+2]=83;image[4*i+3]=255;
    }
    for(int view=0;view<6;++view) {
        constexpr int pad=18, extent=skin_tile-2*pad;
        const auto pts=project_skin(skin,trail,skin_angles[view],.7,view==5,extent,extent,vehicle,grip);
        std::vector<float> depth(extent*extent,-1e6f);
        for(size_t i=0;i<pts.size();i+=3) {
            auto a=pts[i],b=pts[i+1],c=pts[i+2];
            const float det=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            if(std::abs(det)<1e-6f)continue;
            const int xmax=std::min(extent,int(std::ceil(std::max({a.x,b.x,c.x}))));
            const int ymax=std::min(extent,int(std::ceil(std::max({a.y,b.y,c.y}))));
            for(int y=std::max(0,int(std::min({a.y,b.y,c.y})));y<ymax;++y)
            for(int x=std::max(0,int(std::min({a.x,b.x,c.x})));x<xmax;++x) {
                const float dx=x+.5f-a.x,dy=y+.5f-a.y;
                float v=(dx*(c.y-a.y)-dy*(c.x-a.x))/det,u=((b.x-a.x)*dy-(b.y-a.y)*dx)/det;
                float q=1-v-u;
                if(q<0 || v<0 || u<0)continue;
                auto& z=depth[y*extent+x];
                float d=q*a.z+v*b.z+u*c.z;
                if(d<z)continue;
                z=d;
                auto pixel=image.data()+4*((y+pad+view/3*skin_tile)*w+x+pad+view%3*skin_tile);
                auto channel=[&](int k,float r,float s,float t) {
                    pixel[k]=std::uint8_t(std::clamp(255*a.a*(q*r+v*s+u*t)+(1-a.a)*pixel[k],0.f,255.f));
                };
                channel(0,a.r,b.r,c.r);channel(1,a.g,b.g,c.g);channel(2,a.b,b.b,c.b);
            }
        }
    }
    return image;
}
