#include "render/gate_mesh.hpp"
#include "world/race_arch.hpp"

namespace forzero {

const std::vector<RoadArrow>& RoadArrowCache::draw(const CustomRoute& route,std::uint64_t attempt,int next,
                                                  Vec3 rider,MapWorldQuery& world,RoadArrowWork* work) {
    static const std::vector<RoadArrow> empty;
    const auto& line=route.preview;
    if(line.size()<2 || next<0 || size_t(next)>=route.gates.size()) return empty;
    // Limit matching to the current leg at crossings. Preview covers one lap.
    const int stride=int(route.gates.size()-1)/std::max(1,route.laps);
    if(!stride) return empty;
    const size_t last=line.size()-1;
    if(route_!=&route || attempt_!=attempt || world_!=&world) {
        route_=&route;
        attempt_=attempt;
        world_=&world;
        next_=-1;
        anchored_=false;
        length_.resize(line.size());
        prefix_.resize(line.size());
        prefix_[0]=0;
        for(size_t i=1;i<=last;++i) {
            const auto a=line[i-1],b=line[i];
            const double len=std::hypot(b.x-a.x,b.z-a.z);
            length_[i]=len;
            prefix_[i]=prefix_[i-1];
            if(len>=.001) prefix_[i]+=len;
        }
        if(work) work->lengths+=last;
    }
    const int leg=next ? (next-1)%stride+1 : 0;
    if(next_!=next) {
        auto nearest=[&](Vec3 p,size_t begin,size_t end) {
            if(work) work->gate_samples+=end-begin+1;
            double best=1e30;
            size_t result=begin;
            for(size_t i=begin;i<=end;++i) {
                const double x=line[i].x-p.x,z=line[i].z-p.z,d=x*x+z*z;
                if(d<best) {best=d;result=i;}
            }
            return result;
        };
        start_=leg<=1?0:nearest(route.gates[next-1].pos,0,last);
        end_=!leg?0:leg==stride?last:nearest(route.gates[next].pos,start_,last);
        next_=next;
    }
    // Measure the window along the route, including the exit of an upcoming
    // bend. Project onto this leg only, even when another leg crosses it.
    constexpr double spacing=4, behind=6, ahead=112;
    double best=1e30, here=0;
    if(work) work->project_segments+=end_-start_;
    for(size_t i=start_+1;i<=end_;++i) {
        const auto a=line[i-1],b=line[i];
        const double x=b.x-a.x,z=b.z-a.z,len=length_[i];
        if(len<.001) continue;
        const double rx=rider.x-a.x,rz=rider.z-a.z;
        const double t=std::clamp((rx*x+rz*z)/(len*len),0.,1.);
        const double d=(rx-t*x)*(rx-t*x)+(rz-t*z)*(rz-t*z);
        if(d<best) {best=d;here=prefix_[i-1]+t*len;}
    }
    if(start_==end_) here=prefix_[end_];
    const double anchor=spacing*std::round(here/spacing);
    const bool raised=route.gates[next].rise>0 || (next && route.gates[next-1].rise>0);
    const bool changed=!anchored_ || anchor_!=anchor || raised_!=raised;
    if(changed) {
        if(work) ++work->anchors;
        anchored_=true;
        anchor_=anchor;
        raised_=raised;
        projected_=0;
        candidates_.clear();
        candidates_.reserve(size_t((ahead+behind)/spacing)+1);
        const double limit=anchor+ahead;
        double mark=std::max(2.,anchor-behind);
        // Prefix sums use the same addition order as the original scan.
        // upper_bound skips collapsed segments and exact end-of-segment marks.
        const auto begin=std::upper_bound(prefix_.begin(),prefix_.end(),mark);
        for(size_t i=size_t(begin-prefix_.begin());i<=last && mark<=limit;++i) {
            const auto a=line[i-1],b=line[i];
            const double len=length_[i],distance=prefix_[i-1];
            if(len<.001 || mark>=prefix_[i]) continue;
            const double dx=(b.x-a.x)/len,dz=(b.z-a.z)/len;
            for(;mark<prefix_[i] && mark<=limit;mark+=spacing) {
                const double x=a.x+dx*(mark-distance),z=a.z+dz*(mark-distance);
                candidates_.push_back({x,z,dx,dz,0,0,0,mark-anchor});
            }
        }
    }
    // The cutoff remains dependent on the current rider position, even on
    // frames sharing an anchor. Only the visible prefix needs height samples.
    size_t count=0;
    while(count<candidates_.size()) {
        const auto& a=candidates_[count];
        if(std::hypot(a.x-rider.x,a.z-rider.z)>ahead+behind) break;
        ++count;
    }
    if(work && count>projected_) work->height_marks+=count-projected_;
    while(projected_<count) {
        auto& a=candidates_[projected_++];
        const double x=a.x,z=a.z,dx=a.dx,dz=a.dz;
        auto height=[&](double px,double pz) {
            if(raised) if(auto deck=world.course_deck_at(px,pz,{dx,0,dz})) return *deck;
            return world.ride_elevation(px,pz)+kRoadY;
        };
        a.slope=height(x+.5*dx,z+.5*dz)-height(x-.5*dx,z-.5*dz);
        a.cross=height(x-.5*dz,z+.5*dx)-height(x+.5*dz,z-.5*dx);
        a.y=height(x,z)+.045;
    }
    if(changed || count!=visible_.size())
        visible_.assign(candidates_.begin(),candidates_.begin()+count);
    return visible_;
}

std::vector<RoadArrow> road_arrows(const CustomRoute& route,int next,Vec3 rider,MapWorldQuery& world) {
    return RoadArrowCache{}.draw(route,0,next,rider,world);
}

void append_road_arrow(const RoadArrow& a,std::vector<float>& vertices,std::vector<std::uint32_t>& indices) {
    // Route material only: normal carries heading and preview distance,
    // UV carries the horizontal offset from the fixed centre of the arrow.
    auto point=[&](double forward,double side) {
        for(double v:{a.x+a.dx*forward-a.dz*side,a.y+a.slope*forward+a.cross*side,
                      a.z+a.dz*forward+a.dx*side,a.dx,a.ahead_m,a.dz,.035,.88,1.,
                      a.dx*forward-a.dz*side,a.dz*forward+a.dx*side})
            vertices.push_back(float(v));
    };
    const auto i=std::uint32_t(vertices.size()/11);
    point(.72,0); point(-.22,-.83); point(-.72,-.83);
    point(.22,0); point(-.72,.83); point(-.22,.83);
    indices.insert(indices.end(),{i,i+1,i+2,i,i+2,i+3,i,i+3,i+4,i,i+4,i+5});
}

void append_gate_mesh(const RouteGate& gate, bool terminal, bool active, bool workshop,
                      std::vector<float>& vertices, std::vector<std::uint32_t>& indices,bool finish) {
    const Vec3 side=gate.side, fwd=gate.forward;
    const double half=std::max(.001,gate.half_width), road=gate.pos.y+gate.rise-kRoadY;
    const double t=std::clamp(half*.15,.39,.59);
    const arch::Color target=workshop?0xff781d:active?0x02edff:arch::blue;
    const arch::Color trim=workshop?0xff781d:!terminal?arch::ivory:finish?arch::gold:0x2ce099;
    // Even the feet are outside the timing plane. The checks and their
    // borders follow a single chord between the two original supports.
    const arch::Layout frame{half+.414*t,5.09-.082,t,target,trim};
    const double span=(half+.08)*4.15/4.13;
    const double centre=.5*(gate.left_dy+gate.right_dy)*span/half;
    const auto point=[&](double x,double y,double z) {
        const double arc=centre+(gate.right_dy-gate.left_dy)*x/(2*half);
        const double ground=(x<0?gate.left_dy:gate.right_dy)*std::abs(x)/half;
        const double dy=y>=frame.clearance-.01?arc:ground;
        return Vec3{gate.pos.x+side.x*x+fwd.x*z,road+y+dy,gate.pos.z+side.z*x+fwd.z*z};
    };
    // The route material also draws arrows. Negative UV tags reserve the
    // solid arch and the filtered checkerboard without another draw call.
    const auto vertex=[&](Vec3 p,Vec3 n,arch::Color color,double u,double v) {
        for(double value:{p.x,p.y,p.z,n.x,n.y,n.z,((color>>16)&255)/255.,((color>>8)&255)/255.,
                          (color&255)/255.,u,v}) vertices.push_back(float(value));
    };
    const auto quad=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 n,arch::Color color,int checks=0,double tag=-2.) {
        const auto i=std::uint32_t(vertices.size()/11);
        const double u=checks?-3.:tag;
        vertex(a,n,color,u,0);
        vertex(b,n,color,u-checks,0);
        vertex(c,n,color,u-checks,checks?3:0);
        vertex(d,n,color,u,checks?3:0);
        indices.insert(indices.end(),{i,i+1,i+2,i,i+2,i+3});
    };
    const auto box=[&](double x,double y,double width,double height,double depth,arch::Color color,int checks=0) {
        const double w=width*.5,h=height*.5,d=depth*.5;
        const auto a=point(x-w,y-h,-d),b=point(x+w,y-h,-d),c=point(x+w,y+h,-d),e=point(x-w,y+h,-d);
        const auto f=point(x-w,y-h,d),g=point(x+w,y-h,d),j=point(x+w,y+h,d),k=point(x-w,y+h,d);
        quad(f,g,j,k,fwd,color,checks);
        quad(b,a,e,c,{-fwd.x,0,-fwd.z},color,checks);
        quad(a,f,k,e,{-side.x,0,-side.z},color);
        quad(g,b,c,j,side,color);
        quad(e,k,j,c,{0,1,0},color);
        quad(a,b,g,f,{0,-1,0},color);
    };
    arch::build(frame,box,[&](double width,double y,double height,double depth) {
        const int columns=std::clamp(int(std::round(width/.48))*2,8,80);
        box(0,y,width,height,depth,arch::iron,columns);
    });
    if(terminal || active || workshop) for(double s:{-1.,1.}) {
        const double x=s*frame.post;
        box(x,4.45,.45*t,.61,.58*t,target);
        if(terminal) box(x,1.41,.45*t,.25,.58*t,trim);
    }
    // Road paint stays at the previous positions, with a distinct finish.
    for(int i=0;i<13;++i) {
        const double scale=(half+.08)/4.13,x=(-3.4+i*.525)*scale,w=.20*scale,y=kRoadY+.018;
        const auto color=terminal?(i%2?trim:arch::iron):(i%2?target:arch::ivory);
        quad(point(x-w,y,-.30),point(x+w,y,-.30),point(x+w,y,.30),point(x-w,y,.30),{0,1,0},color,0,0);
    }
}
} // namespace forzero
