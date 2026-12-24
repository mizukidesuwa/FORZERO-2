#include "render/gate_mesh.hpp"

namespace forzero {

std::vector<RoadArrow> road_arrows(const CustomRoute& route,int next,Vec3 rider,MapWorldQuery& world) {
    const auto& line=route.preview;
    if(line.size()<2 || next<0 || size_t(next)>=route.gates.size()) return {};
    // Limit matching to the current leg at crossings. Preview covers one lap.
    const int stride=int(route.gates.size()-1)/std::max(1,route.laps);
    if(!stride) return {};
    const int leg=next ? (next-1)%stride+1 : 0;
    auto nearest=[&](Vec3 p,size_t begin,size_t end) {
        double best=1e30;
        size_t result=begin;
        for(size_t i=begin;i<=end;++i) {
            const double x=line[i].x-p.x,z=line[i].z-p.z,d=x*x+z*z;
            if(d<best) {best=d;result=i;}
        }
        return result;
    };
    const size_t last=line.size()-1;
    const size_t start=leg<=1?0:nearest(route.gates[next-1].pos,0,last);
    const size_t end=!leg?0:leg==stride?last:nearest(route.gates[next].pos,start,last);
    const size_t here=nearest(rider,start,end);
    std::vector<RoadArrow> out;
    // Anchor spacing to the course so the markings stay still as the bike moves.
    double distance=0,mark=2;
    const bool raised=route.gates[next].rise>0 || (next && route.gates[next-1].rise>0);
    for(size_t i=1;i<=last && out.size()<16;++i) {
        const auto a=line[i-1],b=line[i];
        const double len=std::hypot(b.x-a.x,b.z-a.z);
        if(len<.001) continue;
        if(i+1<here) {
            distance+=len;
            mark=2+4*std::ceil((distance-2)/4);
            continue;
        }
        const double dx=(b.x-a.x)/len,dz=(b.z-a.z)/len;
        for(;mark<distance+len && out.size()<16;mark+=4) {
            const double x=a.x+dx*(mark-distance),z=a.z+dz*(mark-distance);
            if(std::hypot(x-rider.x,z-rider.z)>75) return out;
            auto height=[&](double px,double pz) {
                if(raised) if(auto deck=world.course_deck_at(px,pz,{dx,0,dz})) return *deck;
                return world.ride_elevation(px,pz)+kRoadY;
            };
            const double slope=height(x+.5*dx,z+.5*dz)-height(x-.5*dx,z-.5*dz);
            const double cross=height(x-.5*dz,z+.5*dx)-height(x+.5*dz,z-.5*dx);
            out.push_back({x,z,dx,dz,height(x,z)+.045,slope,cross});
        }
        distance+=len;
    }
    return out;
}

void append_road_arrow(const RoadArrow& a,std::vector<float>& vertices,std::vector<std::uint32_t>& indices) {
    auto point=[&](double forward,double side) {
        for(double v:{a.x+a.dx*forward-a.dz*side,a.y+a.slope*forward+a.cross*side,
                      a.z+a.dz*forward+a.dx*side,0.,1.,0.,.035,.88,1.,0.,0.})
            vertices.push_back(float(v));
    };
    const auto i=std::uint32_t(vertices.size()/11);
    point(.72,0); point(-.22,-.83); point(-.72,-.83);
    point(.22,0); point(-.72,.83); point(-.22,.83);
    indices.insert(indices.end(),{i,i+1,i+2,i,i+2,i+3,i,i+3,i+4,i,i+4,i+5});
}

void append_gate_mesh(const RouteGate& gate, bool terminal, bool active, bool workshop,
                      std::vector<float>& vertices, std::vector<std::uint32_t>& indices) {
    // FORZERO-6 world/geometry.js trackBanner measures heights from terrain,
    // while RouteGate::pos already includes ROAD_Y. Keep timing bounds unmodified.
    const Vec3 side = gate.side, fwd = gate.forward;
    const double scale = (gate.half_width + .08) / 4.13;
    const double road = gate.pos.y + gate.rise - kRoadY;
    const auto point = [&](double x, double y, double z) {
        const double dy = (x < 0 ? gate.left_dy : gate.right_dy) * std::abs(x) / std::max(.001, gate.half_width);
        return Vec3{gate.pos.x + side.x*x + fwd.x*z, road + y + dy, gate.pos.z + side.z*x + fwd.z*z};
    };
    const auto vertex = [&](Vec3 p, Vec3 normal, Vec3 rgb) {
        for (auto v : {p.x, p.y, p.z, normal.x, normal.y, normal.z, rgb.x, rgb.y, rgb.z, 0., 0.})
            vertices.push_back(static_cast<float>(v));
    };
    const auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n, Vec3 color) {
        const auto i = static_cast<std::uint32_t>(vertices.size() / 11);
        for (auto p : {a, b, c, d}) vertex(p, n, color);
        indices.insert(indices.end(), {i, i+1, i+2, i, i+2, i+3});
    };
    const auto box = [&](double x, double y, double w, double h, double d, Vec3 color) {
        const auto a = point(x-w,y-h,-d), b = point(x+w,y-h,-d), c = point(x+w,y+h,-d), e = point(x-w,y+h,-d);
        const auto f = point(x-w,y-h, d), g = point(x+w,y-h, d), j = point(x+w,y+h, d), k = point(x-w,y+h, d);
        quad(f,g,j,k,fwd,color);
        quad(b,a,e,c,{-fwd.x,0,-fwd.z},color);
        quad(a,f,k,e,{-side.x,0,-side.z},color);
        quad(g,b,c,j,side,color);
        quad(e,k,j,c,{0,1,0},color);
        quad(a,b,g,f,{0,-1,0},color);
    };
    const auto tube = [&](bool upright, double axis, double start, double end, double r0, double r1, Vec3 color) {
        const int sides = upright ? 9 : 8;
        const auto base = static_cast<std::uint32_t>(vertices.size() / 11);
        for (int i = 0; i < sides; ++i) {
            const double a = kTau*i/sides, u = std::cos(a), v = std::sin(a);
            const Vec3 n = upright ? Vec3{side.x*u + fwd.x*v,0,side.z*u + fwd.z*v}
                                   : Vec3{fwd.x*v,u,fwd.z*v};
            auto ring = [&](double offset, double r) {
                return upright ? point(axis+r*u,offset,r*v) : point(offset,axis+r*u,r*v);
            };
            vertex(ring(start,r0),n,color);
            vertex(ring(end,r1),n,color);
            const auto j = base + i*2, k = base + ((i+1)%sides)*2;
            indices.insert(indices.end(), {j,j+1,k+1,j,k+1,k});
        }
    };

    const Vec3 tone = terminal ? Vec3{.81,.82,.50} : Vec3{.61,.71,.30};
    const Vec3 dark{.037,.082,.052};
    const Vec3 accent = workshop ? Vec3{1,.67,.09} : active ? Vec3{.06,.81,.94} : tone;
    tube(false, 5.09, -4.15*scale, 4.15*scale, .082, .082, dark);
    tube(false, 5.52, -4.15*scale, 4.15*scale, .079, .079, {.043,.093,.061});
    for (double x : {-4.13*scale,4.13*scale}) {
        tube(true, x, .008, 5.70, .109, .091, {.038,.095,.063});
        tube(true, x, 4.88, 5.72, .118, .118, tone);
        box(x, .078, .29, .078, .245, {.12,.13,.085});
        box(x, 1.26, .135, .27, .115, accent);
    }
    box(0, 5.31, 3.97*scale, .265, .096, accent);
    for (int i = 0; i < 13; ++i) {
        const double x = (-3.4 + i*.525)*scale, w = .20*scale, y = kRoadY+.018;
        const Vec3 color = terminal ? (i%2 ? Vec3{.89,.80,.56} : dark) : (i%2 ? tone : Vec3{.60,.69,.34});
        quad(point(x-w,y,-.30), point(x+w,y,-.30), point(x+w,y,.30), point(x-w,y,.30), {0,1,0}, color);
    }
}

} // namespace forzero
