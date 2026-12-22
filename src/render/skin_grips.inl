// First-person attachment and controls from render/rider-view.js and
// ride/skin-animation.js. The input skin and third-person pose stay immutable.
namespace {
V rgb(int n) { return V{double(n>>16),double((n>>8)&255),double(n&255)}*(1./255); }

void transform_grip(RiderLimbsMesh& out,size_t first,const Mat4& matrix) {
    const auto& m=matrix.m;
    for(size_t i=first;i<out.vertices.size();i+=11) for(int k:{0,3}) {
        auto* v=out.vertices.data()+i+k;
        V t=V{m[0],m[1],m[2]}*v[0]+V{m[4],m[5],m[6]}*v[1]+V{m[8],m[9],m[10]}*v[2];
        if(!k)t=t+V{m[12],m[13],m[14]};
        v[0]=float(t.x);v[1]=float(t.y);v[2]=float(t.z);
    }
}

constexpr V palm{-.012,.009,0};
void grip_arm(RiderLimbsMesh& out,const RiderSkin* skin,double side,const Mat4& hand,const Mat4& arm) {
    const V elbow{-.21,-.135,.14*side};
    if(!skin) {
        const Part base;
        Emit e{out,base};
        size_t first=out.vertices.size();
        e.box(palm,{.088,.060,.070},rgb(0x293b41),true,0,-.13);
        transform_grip(out,first,hand);
        first=out.vertices.size();
        auto point=[&](double t){return lerp(palm,elbow,t);};
        e.tube(elbow,palm,.047,.032,rgb(0xe0a67e),9);
        e.tube(elbow,point(2.65),.047,.062,rgb(0xe0a67e),9);
        e.tube(point(.105),point(.257),.037,.040,rgb(0x293b41),10);
        e.tube(point(.257),point(.287),.040,.039,rgb(0x4aa4c4),10);
        e.tube(point(.291),point(.308),.039,.039,rgb(0x213c49),10);
        transform_grip(out,first,arm);
        return;
    }
    auto has=[](const Part& p,std::initializer_list<std::string_view> words){
        for(auto word:words) if(p.id.find(word)!=std::string::npos)return true;
        return false;
    };
    auto distal=[&](const Part& p){
        return p.role==(side<0?0:1) && !has(p,{"shoulder","upper","elbow","armband"});
    };
    const auto& parts=skin->geometry->parts;
    constexpr double range=.115;
    const Part *link=nullptr,*solid=nullptr;
    auto reach=[](const Part& p){return std::max(p.from.x,p.to.x);};
    for(const auto& p:parts) if(distal(p) && p.primitive=="tube"){
        if(has(p,{"forearm","lower"})){link=&p;break;}
        if(!has(p,{"cuff","watch","finger","thumb"}) && (!link || reach(p)>reach(*link)))link=&p;
    }
    V start{},end{};
    if(link){
        start=link->from;end=link->to;
        if(start.x>end.x)std::swap(start,end);
    }
    bool named=false;
    for(const auto& p:parts) if(distal(p) && p.primitive!="tube") {
        bool match=has(p,{"hand","glove","gripper","paw","palm"});
        if(!match && (named || (link && len(p.center-end)>=range)))continue;
        if(!solid || (match && !named) || p.center.x>solid->center.x){solid=&p;named=match;}
    }
    if(!link && !solid)return;
    const V joint=solid?solid->center:end,axis=start-end;
    for(const auto& p:parts) if(distal(p)){
        bool tube=p.primitive=="tube";
        if(&p!=link && (tube?std::min(len(p.from-joint),len(p.to-joint)):len(p.center-joint))>range)continue;
        bool sleeve=&p==link || has(p,{"forearm","wrist","cuff","watch","sleeve"});
        auto place=[&](V x) {
            if(!sleeve || !link)return palm+(x-joint);
            V offset=x-end;
            return palm+offset+(elbow-palm-axis)*clamp(dot(offset,axis)/std::max(1e-8,dot(axis,axis)),0.,1.);
        };
        size_t first=out.vertices.size();
        Emit e{out,p};
        if(tube)e.tube(place(p.from),place(p.to),p.radius,p.radius2,p.color,p.sides);
        else if(!p.faces.empty())e.surface([&](V v){return place(p.center)+(v-p.center);});
        else if(p.primitive=="ellipsoid")e.ball(place(p.center),p.yaw,p.roll);
        else e.box(place(p.center),p.size,p.color,p.primitive=="bevel-box",p.yaw,p.roll);
        transform_grip(out,first,sleeve?arm:hand);
    }
}
}

// ride-feedback.js createRideFeedback(true), ride-controls.js rideFeedback.
// Advance once per presentation frame, independent of first-person visibility.
void GripFeedback::update(const Rider& r,double dt) {
    const auto& c=r.terrain_contact;
    const bool center=r.surface_kind=="gravel";
    auto gravel=[&](bool down,const auto& material) {
        return r.has_terrain_contact ? down && (material ? *material=="gravel" : center) : center;
    };
    const double share=.5*(gravel(c.front,c.front_surface)+gravel(c.rear,c.rear_surface));
    const double roughness=std::max(share,r.roughness)*clamp(std::abs(r.speed)/10,0.,1.);
    amplitude=mix(amplitude,roughness*.007,1-std::exp(-8*dt));
    phase=std::fmod(phase+dt*21*(2*kPi),2*kPi);
    const double travel=r.has_suspension?r.suspension.front.travel:0;
    compression=.037*std::max({clamp(r.landing_impulse,0.,1.),r.contact_impulse*.58,clamp(travel/.037,0.,1.)});
    vibration=std::sin(phase)*(amplitude+(r.crash_time?r.contact_impulse*.008:0.));
}

Mat4 build_grip_mesh(RiderLimbsMesh& out,const RiderSkin* skin,const Rider& r,
                     const CameraFrame& cam,const Vec3& grip,double brake_pitch,
                     const BikeStyle& style,const float* paint,const GripFeedback& feedback) {
    out.vertices.clear(); out.indices.clear();
    const bool trail=r.vehicle==VehicleId::Trail;
    const double width=trail?.316:grip.z;
    const double stroke=r.has_suspension?clamp(r.suspension.front.travel-r.suspension.rear.travel,-.08,.08):0;
    const V rim=rgb(0x293235),metal=rgb(0x99a9ab),rubber=rgb(0x20262b);
    const V color=paint?V{paint[0],paint[1],paint[2]}:rgb(trail?0xcc5a34:0x29746d);
    const V trim=trail?(style[4]?rgb(trail_trim_color(style[4])):rubber):
                       rgb(style[4]==2?0xe28532:style[4]==1?0x925c38:0x242d2b);
    Part base;
    Emit e{out,base};
    e.tube({-.18,-.2,0},{0,-.036,0},.039,.028,color,12);
    e.tube({-.56,-.59,0},{-.18,-.2,0},.052,.039,color,12);
    if(trail) {
        e.box({.058,-.025,0},{.12,.040,.202},color,true);
        e.box({.239,-.095,0},{.27,.036,.13},color,true);
        e.box({.39,-.086,0},{.11,.037,.091},color,true);
        auto dial=[](double y,double radius=0,double angle=0) {
            return V{.068,.043,0}+rotate({radius*std::cos(angle),y,radius*std::sin(angle)},.76,0);
        };
        e.tube(dial(-.037),dial(-.004),.077*.91,.077,rgb(0x242e37),24);
        e.tube(dial(-.004),dial(.002),.077,.077,rgb(0xa0afa9),24);
        e.tube(dial(.002),dial(.004),.072,.070,rgb(0x17262f),24);
        for(int i=0;i<=20;++i) {
            const double angle=2.16*(i/10.-1),w=i%2?.0011:.0022;
            e.tube(dial(.005,i%2?.059:.052,angle),dial(.005,.064,angle),w,w,rgb(i>=17?0xf27038:0xe0e9d9),5);
        }
        const double a=2.16*(2*clamp(std::abs(r.speed)*3.6/100,0.,1.)-1);
        e.tube(dial(.010,-.014,a),dial(.010,.060,a),.0045,.0026,rgb(0xf27038),6);
        e.tube(dial(.005),dial(.014),.011,.008,rgb(0xd1d7cd),10);
    }
    const size_t hub=out.vertices.size();
    e.tube({0,-.08,0},{0,.016,0},.033,.028,rim,14);
    e.tube({0,.016,0},{0,.020,0},.015,.015,metal,12);
    e.tube({0,.020,0},{0,.021,0},.007,.007,rim,6);
    if(!trail)e.box({.013,.002,0},{.04,.038,.104},rim,true);
    for(double side:{-1.,1.}){
        const double z=width*side;
        if(trail){
            e.box({.052,.036,side*.30},{.074,.052,.178},color,true);
            e.box({.013,.039,side*.30},{.009,.025,.135},rubber,true);
            e.tube({.052,.03,side*.37},{0,.008,side*.385},.011,.008,rim,10);
        } else e.tube({.009,.019,side*.039},{.009,.024,side*.039},.006,.005,metal,6);
        e.tube({},{.026,.007,z*.65},.015,.014,metal,12);
        e.tube({.026,.007,z*.65},{0,0,z},.015,.014,trim,12);
        e.tube({0,0,z*.82},{0,0,z*1.22},.021,.021,trim,12);
        for(double k:{.68,.74,1.18})e.tube({0,0,z*k},{0,0,z*(k+.025)},.022,.022,metal,12);
        e.box({.009,.008,z*.742},{.045,.038,.046},rubber,true);
        e.tube({.006,.026,z*.742},{.006,.030,z*.742},.007,.007,metal,6);
        e.box({-.015,.011,z*.742},{.007,.012,.022},rgb(side<0?0x8bafa8:0xda714b));
        e.tube({.024,.011,z*.742},{.135,.019,z*.48},.004,.004,rim,6);
        e.tube({.135,.019,z*.48},{.165,-.072,z*.27},.004,.004,rim,6);
        e.tube({.165,-.072,z*.27},{.056,-.114,0},.004,.004,rim,6);
        if(!trail && style[0]){
            e.tube({.03,.045,z},{0,0,z},.023,.021,trim,10);
            e.tube({0,0,z},{-.066,-.057,z*1.08},.018,.016,trim,10);
        }
        e.tube({.015,0,z*.74},{.11,-.067,z*.36},.004,.004,rim,6);
        e.tube({.11,-.067,z*.36},{.04,-.12,0},.004,.004,rim,6);
        const auto lever=out.vertices.size();
        e.tube({.013,.006,-side*.06},{.065,.007,-side*.032},.01,.008,metal,10);
        e.tube({.065,.007,-side*.032},{.061,.002,side*.069},.008,.006,metal,10);
        transform_grip(out,lever,mat4_placement({0,0,z},0,side*r.brake*.29));
        const double twist=trail && side>0?-r.throttle*.33:0;
        const auto hand=mat4_placement({0,0,z},0,0,twist);
        const auto bend=mat4_placement(palm,0,0,-brake_pitch*4.5+feedback.compression*3+stroke*.72-twist);
        grip_arm(out,skin,side,hand,mat4_multiply(hand,mat4_multiply(bend,mat4_placement(palm*(-1)))));
    }
    transform_grip(out,hub,mat4_placement({},0,-r.steering*.27));
    const bool portrait=cam.tan_half_fov_x<cam.tan_half_fov_y;
    double scale=std::min(1.,cam.tan_half_fov_x*(portrait?.34/width:1.26));
    Mat4 basis;
    auto column=[&](int i,V p){
        basis.m[i]=float(p.x);basis.m[i+1]=float(p.y);basis.m[i+2]=float(p.z);
    };
    column(0,cam.back*(-scale));column(4,cam.up*scale);column(8,cam.right*scale);column(12,cam.eye);
    const double heave=feedback.compression*.64-brake_pitch*.48-stroke*.26+r.tuck*.016-r.stand*.018+
                       r.front_lift*.12+feedback.vibration*.4;
    const double roll=clamp(r.lean*.17+r.chair_roll*.26,-.12,.12);
    double y=(portrait?-.174:-.247)*cam.tan_half_fov_y/.56;
    return mat4_multiply(basis,mat4_placement({.67/scale,y/scale+heave,0},roll));
}
