// Orthographic turntable, sorted back to front in the same HUD pass as the menu.
// The pose is independent of the paused simulation.
void draw_skin_preview(Canvas& c,const HudState& state,float x,float y,float w,float h) {
    const auto& skin=*state.skin_preview;
    const auto now=std::chrono::steady_clock::now().time_since_epoch();
    const double t=std::chrono::duration<double>(now).count();
    const bool trail=skin.trail&&(!skin.bike||state.vehicle==VehicleId::Trail);
    Rider pose{};
    pose.steering=.55*std::sin(1.8*t);
    pose.pedal_phase=-t*3.6;
    pose.travel=t*.7;
    const Vec3 pivot{.36,1.04,0};
    auto steer=mat4_multiply(mat4_placement(pivot,0,-.25*pose.steering),mat4_placement({-pivot.x,-pivot.y,0}));
    RiderLimbsMesh mesh;
    build_skin_mesh(mesh,skin,pose,steer,trail);
    c.box(x,y,w,h,{.165f,.239f,.325f,1},14);
    const bool full=h>220;
    const double turn=t*.55,co=std::cos(turn),si=std::sin(turn);
    struct Point { float x,y,z; Color color; };
    std::vector<Point> points;
    points.reserve(mesh.vertices.size()/11);
    float xmin=99,xmax=-99,ymin=99,ymax=-99;
    for(std::size_t k=0;k<mesh.vertices.size();k+=11) {
        const auto* v=mesh.vertices.data()+k;
        float X=float(co*v[0]-si*v[2]), Z=float(si*v[0]+co*v[2]);
        float Y=v[1]-.13f*Z;
        float light=.78f+.35f*std::max(0.f,v[4]*.74f+float(si*v[3]+co*v[5])*.61f);
        if(v[9]==-17)light+=.32f*v[10];
        points.push_back({X,Y,Z,{v[6]*light,v[7]*light,v[8]*light,v[9]==-18?.68f:1.f}});
        xmin=std::min(xmin,X);xmax=std::max(xmax,X);
        ymin=std::min(ymin,Y);ymax=std::max(ymax,Y);
    }
    float scale=std::min((w-22)/std::max(.01f,xmax-xmin),(h-(full?78:10))/std::max(.01f,ymax-ymin));
    float cx=x+w*.5f-(xmin+xmax)*.5f*scale,cy=y+h*.5f+(ymin+ymax)*.5f*scale;
    if(full){
        c.text(x+18,y+26,14,trail?"摩托车坐姿":"自行车踩踏",ice,Face::Bold);
        c.text(x+w*.5f,y+h-16,16,skin.label,white,Face::Bold,.5f,w-28);
    }
    struct FaceDepth { unsigned offset;float depth; };
    std::vector<FaceDepth> triangles;
    triangles.reserve(mesh.indices.size()/3);
    for(unsigned i=0;i<mesh.indices.size();i+=3){
        auto* f=mesh.indices.data()+i;
        triangles.push_back({i,points[f[0]].z+points[f[1]].z+points[f[2]].z});
    }
    std::sort(triangles.begin(),triangles.end(),[](auto a,auto b){return a.depth<b.depth;});
    for(auto f:triangles)for(unsigned k=0;k<3;k++){
        auto& v=points[mesh.indices[f.offset+k]];
        c.verts.push_back(c.point(cx+v.x*scale,cy-v.y*scale,v.color));
    }
}
