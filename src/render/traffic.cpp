#include "render/traffic.hpp"
#include "render/traffic_car_mesh.hpp"
#include "render/mesh_pack.hpp"
#include "render/place_dressing.hpp"
#include "world/work_barrier.hpp"
#include "world/map_world_query.hpp"

namespace forzero {
namespace {
struct StreetGeometry {
    SubmeshData& mesh;
    void quad(Vec3 p,Vec3 u,Vec3 v,Vec3 color) {
        using namespace rigid;
        auto n=rigid::unit(rigid::cross(u,v));
        auto start=mesh.vertex_count;
        for (auto q:{p,p+u,p+u+v,p+v}) {
            for (auto a:{q,n,color}) mesh.vertices.insert(mesh.vertices.end(),{float(a.x),float(a.y),float(a.z)});
            mesh.vertices.insert(mesh.vertices.end(),{0,0});
        }
        for (auto k:{0,1,2,0,2,3}) mesh.indices.push_back(start+k);
        mesh.vertex_count+=4;
        mesh.index_count+=6;
    }
    void box(Vec3 center,Vec3 half,Vec3 color) {
        using namespace rigid;
        Vec3 x{half.x,0,0},y{0,half.y,0},z{0,0,half.z};
        auto faces=[&](Vec3 a,Vec3 b,Vec3 c){
            quad(center+a-b-c,b*2,c*2,color);
            quad(center-a-b-c,c*2,b*2,color);
        };
        faces(x,y,z);faces(y,z,x);faces(z,x,y);
    }
};
struct Range {
    double fade, draw;
};
constexpr Range cycle{164,204}, motor{184,226}, city{188,232};

bool outside_draw_range(const TrafficActor& a,double time,Vec3 eye,double range) {
    // A response can move the actor or disconnect an object from its path.
    // These poses and work facilities must always reach the original solver.
    if(a.barrier || a.role==TrafficActor::Cone || !a.path || a.path->bounds.empty()) return false;
    if(a.responses && (a.index<0 || std::size_t(a.index)>=a.responses->affected.size() ||
                       a.responses->affected[a.index])) return false;
    const double d=traffic_distance(a,time);
    const auto& path=*a.path;
    if(d>=path.length) return true;
    if(!std::isfinite(d) || d<0) return false;
    const auto block=std::size_t(d/TrafficPath::block);
    if(block>=path.bounds.size()) return false;
    const auto& b=path.bounds[block];
    // The indexed block contains both endpoints and all intervening knots.
    const double extra=a.motion ? std::abs(a.motion->shift(time)) : 0;
    const double margin=range+std::abs(a.offset)+std::abs(a.shift)+extra+1;
    return eye.x<b.left-margin || eye.x>b.right+margin ||
           eye.z<b.top-margin || eye.z>b.bottom+margin;
}

bool visible(const CameraFrame& camera, Vec3 p, const TrafficActor& actor,double body_height=0) {
    if (!camera.initialized) return true;
    const bool loose=actor.role==TrafficActor::Cone;
    const double radius = loose ? actor.height : std::hypot(actor.half_l, actor.half_w);
    const double h = actor.height ? std::max(actor.height,body_height) : 3.8;
    const auto& m = camera.vp.m;
    // D3D/Vulkan clip depth is [0,w]. Reject only when all eight corners
    // are outside the same plane, including at the near clip.
    for (int axis = 0; axis < 3; axis++)
        for (int side : {-1, 1}) {
            auto coefficient = [&](int i) { return (axis == 2 && side == 1 ? 0 : m[i + 3]) + side * m[i + axis]; };
            auto x = coefficient(0), y = coefficient(4), z = coefficient(8);
            if (x * p.x + y * (p.y + (y > 0 ? h : loose ? -h : -.1)) + z * p.z + coefficient(12) +
                    radius * (std::abs(x) + std::abs(z)) <
                0)
                return false;
        }
    return true;
}

void cue(std::vector<TrafficDraw>& result, const CameraFrame& camera, const Rider& rider, const TrafficActor& actor,
         const TrafficPose& pose, Vec3 p, double time, double distance, float opacity) {
    constexpr double horizon = 6.5, step = .5;
    if (distance < 10 || rider.speed < 1 || distance > (rider.speed + actor.speed) * horizon + actor.half_l) return;
    double fx = std::cos(rider.heading), fz = std::sin(rider.heading);
    double dx = p.x - rider.position.x, dz = p.z - rider.position.z;
    if (dx * fx + dz * fz < 0 || std::abs(p.y - rider.position.y) > 2.2) return;
    double across = (pose.forward.z * fx - pose.forward.x * fz) * actor.direction;
    bool side = std::abs(across) > .55;
    double best = 2.6 + actor.half_w, at = 0;
    if (std::abs(dz * fx - dx * fz) > best + std::abs(across) * actor.speed * horizon + 4) return;
    for (double t = step; t <= horizon; t += step) {
        auto next = traffic_position(actor, time + t);
        if (!next || next->entering || next->opacity < actor.collision_opacity) continue;
        double x = next->point.x - rider.position.x, z = next->point.z - rider.position.z;
        double longitudinal = std::max(0., std::abs(x * fx + z * fz - rider.speed * t) - actor.half_l -
                                               (rider.speed + actor.speed) * step * .5);
        double miss = std::hypot(longitudinal, z * fx - x * fz);
        if (miss < best) {
            best = miss;
            at = t;
        }
    }
    double alpha = opacity * clamp((horizon - at) / 1.45, 0, 1) * clamp((distance - 10) / 12, 0, 1) *
                   clamp(2.6 + actor.half_w - best, 0, 1);
    if (alpha <= 0) return;
    double scale = std::max(.58, distance * .023);
    p.y += (actor.height ? actor.height : 2) + 1.2 * scale;
    auto matrix = mat4_placement(p, 0, std::atan2(camera.back.x, camera.back.z) + (side && across < 0 ? kPi : 0));
    for (int i = 0; i < 12; i++) matrix.m[i] *= float(scale);
    result.push_back({side ? 0u : 1u, matrix, float(alpha)});
}
} // namespace

std::size_t append_place_meshes(MeshPack& pack) {
    const auto base=pack.submeshes.size();
    const Vec3 metal{.075,.12,.14},wood{.64,.32,.12},ivory{.96,.94,.82},
        teal{.025,.32,.32},blue{.025,.16,.62},leaf{.12,.41,.16};
    for (auto type:{PlaceModel::Rack,PlaceModel::Entry,PlaceModel::Seat,PlaceModel::BusySeat}) {
        StreetGeometry g{pack.submeshes.emplace_back()};
        if (type==PlaceModel::Rack) {
            g.mesh.name="Cycle stands";
            for (double x:{-.64,.04,.72,1.4}) {
                for (double z:{-.45,.45}) g.box({x,.37,z},{.034,.45,.034},metal);
                g.box({x,.82,0},{.034,.034,.49},metal);
                g.box({x,.58,0},{.034,.021,.45},teal);
            }
            g.box({-1.18,.72,0},{.036,.8,.036},metal);
            g.box({-1.18,1.48,0},{.28,.29,.043},blue);
            for (double z:{-.045,.045}) {
                g.box({-1.30,1.48,z},{.032,.19,.008},ivory);
                g.box({-1.06,1.56,z},{.032,.105,.008},ivory);
                for (double y:{1.48,1.64}) g.box({-1.18,y,z},{.11,.03,.008},ivory);
            }
        } else if (type==PlaceModel::Entry) {
            g.mesh.name="Planters and menu";
            for (double side:{-1.,1.}) {
                g.box({side*.34,.54,0},{.036,.63,.08},wood);
                g.box({side*.34,.04,0},{.055,.07,.28},wood);
                g.box({side*.88,.21,0},{.25,.28,.25},wood);
                g.box({side*.88,.48,0},{.28,.04,.28},metal);
                g.box({side*.88,.61,0},{.25,.13,.22},leaf);
                g.box({side*.91,.76,0},{.16,.09,.15},teal);
            }
            g.box({0,.72,0},{.31,.43,.057},teal);
            for (double z:{-.061,.061}) {
                g.box({0,1.,z},{.22,.052,.008},wood);
                for (int i=0;i<4;++i) g.box({-.04,.84-i*.11,z},{i%2?.18:.21,.014,.008},ivory);
            }
        } else {
            g.mesh.name="Stop bench";
            for (double x:{-.89,.35}) g.box({x,.18,0},{.054,.27,.24},metal);
            for (double z:{-.21,0.,.21}) g.box({-.27,.46,z},{.86,.037,.092},wood);
            for (double y:{.63,.8}) g.box({-.27,y,-.245},{.86,.079,.038},wood);
            for (double x:{-.89,.35}) g.box({x,.62,-.3},{.036,.28,.031},metal);
            g.box({1.01,.81,0},{.038,.9,.038},metal);
            g.box({1.01,1.48,0},{.32,.38,.05},teal);
            for (double z:{-.055,.055}) {
                g.box({1.01,1.64,z},{.24,.11,.009},ivory);
                for (double x:{.88,1.14}) g.box({x,1.5,z},{.044,.04,.009},ivory);
                const int count=type==PlaceModel::BusySeat?3:1;
                for (int i=0;i<count;++i) g.box({.82+.18*i,1.29,z},{.06,.036,.009},wood);
            }
        }
    }
    return base;
}

std::size_t append_barrier_meshes(MeshPack& pack) {
    using namespace rigid;
    const auto base=pack.submeshes.size();
    const Vec3 orange{1,.135,.012}, white{.97,.96,.86}, charcoal{.033,.043,.053}, amber{1,.54,.027};
    for (auto type:{WorkType::Panel,WorkType::Ballast}) for (int i:{0,1}) {
        auto& mesh=pack.submeshes.emplace_back();
        mesh.name=i?"Reflective panel":"Ballast foot";
        StreetGeometry geometry{mesh};
        auto quad=[&](Vec3 p,Vec3 u,Vec3 v,Vec3 c){geometry.quad(p,u,v,c);};
        auto box=[&](Vec3 p,Vec3 half,Vec3 c){geometry.box(p,half,c);};
        const auto half=works::preset(type).sections[i].half;
        if (type==WorkType::Ballast) {
            mesh.name=i?"Hazard board":"Rubber ballast";
            box({},half,i?amber:charcoal);
            // Keep the ballast legible after the sign tips face down.
            if (!i) {
                for (double z:{-.55,.55})
                    quad({-.18,-half.y-.001,z-.04},{.36,0,0},{0,0,.08},amber);
                for (int j=-3;j<=3;++j)
                    quad({-.15,-half.y-.001,j*.116-.025},{.30,0,0},{0,0,.05},{.11,.12,.12});
            }
            for (double side:{-1.,1.}) {
                double x=side*half.x;
                if (!i) {
                    for (int rib=-5;rib<=5;++rib)
                        box({x,0,rib*.118},{.006,.062,.032},{.08,.091,.10});
                    for (double z:{-.57,.57}) box({x+side*.008,0,z},{.003,.035,.063},white);
                    continue;
                }
                for (double y:{-.32,.32}) box({x,y,0},{.004,.033,.73},charcoal);
                for (int k=0;k<4;++k) {
                    Vec3 p{x+side*.003,-.28,-.734+k*.342};
                    Vec3 u{0,.56,.267},v{0,0,.167};
                    quad(p,side>0?u:v,side>0?v:u,charcoal);
                }
                for (double z:{-.62,.62}) {
                    box({x+side*.005,.32,z},{.002,.019,.087},white);
                    box({x+side*.004,-.326,z},{.008,.064,.083},charcoal);
                    box({x+side*.014,-.326,z},{.004,.023,.023},amber);
                }
            }
            continue;
        }
        box({},half,i?orange:charcoal);
        for (double sign:{-1.,1.}) {
            for (double z:{-.55,.55}) {
                if (!i) box({sign*.24,0,z},{.004,.036,.085},amber);
                else {
                    box({sign*.068,-.33,z},{.008,.06,.07},charcoal);
                    box({sign*.079,-.33,z},{.004,.02,.02},white);
                }
            }
            if (!i) continue;
            box({sign*.066,.31,0},{.003,.025,.72},white);
            box({sign*.066,-.24,0},{.003,.018,.72},charcoal);
            for (int k=0;k<5;++k) {
                Vec3 p{sign*.068,-.177,-.707+k*.278};
                Vec3 u{0,.411,.147},v{0,0,.134};
                quad(p,sign>0?u:v,sign>0?v:u,white);
            }
        }
    }
    return base;
}

std::size_t append_car_meshes(MeshPack& pack) {
    const auto base=pack.submeshes.size();
    for(bool large:{false,true}) for(int i=0;i<cars::Count;++i)
        cars::Coachwork(pack.submeshes.emplace_back(),cars::Style(i),large).build();
    return base;
}

void sample_motor_visuals(TrafficDraw& draw,const TrafficActor& a,double time,double distance,double radius) {
    // The decision interval is 0.2 s. Compare velocities across it so
    // stepped speed changes don't turn into isolated single-frame flashes.
    const double speed=traffic_speed(a,time);
    const double loss=traffic_speed(a,time-.30)-speed;
    draw.brake=float(clamp((loss-.12)/.43,0.,1.));
    draw.spoke_cos=draw.spoke_sin=0;
    if (radius<=0 || distance>=38) return;
    const auto path=traffic_distance(a,time);
    if (!std::isfinite(path)) return;
    // Only the four spokes carry angular detail. The rotationally symmetric
    // tyre stays tangent to the road. Fade contrast before temporal aliasing.
    const double angle=4*a.direction*path/radius;
    const double contrast=clamp((38-distance)/20,0,1)*clamp((47-speed/radius)/19,0,1);
    draw.spoke_cos=float(contrast*std::cos(angle));
    draw.spoke_sin=float(contrast*std::sin(angle));
}

std::vector<TrafficDraw> prepare_traffic(const TrafficSystem& traffic, double time, MapWorldQuery& world,
                                         const CameraFrame& camera, const Rider& rider, bool hints, const Vec3* shuttle, double bus_half_length,
                                         std::size_t barrier_base,TrafficDrawWork* work,std::size_t car_base,TrafficObserver* nearby) {
    std::vector<TrafficDraw> result;
    if(work) work->cue_visible=false;
    for (auto& a : traffic.actors()) {
        Range range = a.pedal >= 0 ? cycle : a.schedule ? motor : city;
        if (a.barrier && a.responses) {
            auto route=traffic_route_pose(a,time);
            auto saved=works::sample(a,time);
            if (route && route->opacity>0 && !(saved && saved->hidden)) {
                auto site=works::anchor(a,*route);
                if (saved || std::hypot(site.point.x-camera.eye.x,site.point.z-camera.eye.z)<range.draw+1) {
                    rigid::Body initial;
                    auto type=works::track_for(a).type(works::cycle(a,time));
                    const auto& shape=works::preset(type);
                    if (!saved) initial=works::placed(site,world,shape);
                    for (int i:{0,1}) {
                        auto child=saved?rigid::Body{}:shape.child(initial,i);
                        auto origin=saved?saved->centers[i]:child.center;
                        auto axes=saved?saved->axes[i]:child.frame;
                        double distance=std::hypot(origin.x-camera.eye.x,origin.z-camera.eye.z);
                        if (distance>=range.draw || !visible(camera,origin,a)) continue;
                        auto m=mat4_placement(origin,0,0);
                        int k=0;
                        for (auto v:{axes.x,axes.y,axes.z}) {
                            m.m[k++]=float(v.x);
                            m.m[k++]=float(v.y);
                            m.m[k++]=float(v.z);
                            ++k;
                        }
                        result.push_back({barrier_base+(type==WorkType::Ballast?2:0)+i,m,float(std::min(route->opacity,
                                          (range.draw-distance)/(range.draw-range.fade)))});
                    }
                }
            }
        }
        if((!work || !work->full_scan) && outside_draw_range(a,time,camera.eye,range.draw)) {
            if(work) ++work->outside;
            continue;
        }
        if(work) ++work->poses;
        auto pose = traffic_position(a, time);
        if (!pose || pose->opacity <= 0) continue;
        auto p = pose->point;
        double d = std::hypot(p.x - camera.eye.x, p.z - camera.eye.z);
        if (d >= range.draw) continue;
        rigid::Frame frame;
        const bool loose=a.role==TrafficActor::Cone;
        if (pose->orientation) frame=*pose->orientation;
        else if (loose) {
            auto ground=traffic_ground(world,p);
            p=ground.point;
            frame=light::place(light::marker(),ground,pose->forward).frame;
        } else p.y += traffic_elevation(world, *pose);
        if (shuttle && std::abs(p.y-shuttle->y)<3 && std::hypot(p.x-shuttle->x,p.z-shuttle->z)<a.half_l+bus_half_length) continue;
        if(nearby && d<55 && !loose && !a.barrier)
            nearby->observe(std::size_t(&a-traffic.actors().data()),a,p,pose->forward,traffic_speed(a,time),pose->opacity);
        const auto car=car_base==std::size_t(-1) ? cars::Finish{} :
            cars::finish(a,&a-traffic.actors().data(),world.campus());
        if (!visible(camera, p, a,car.height)) continue;
        double heading = std::atan2(pose->forward.z * a.direction, pose->forward.x * a.direction);
        double pitch = !loose && traffic.pitch() ? std::atan(world.rider_grade(p, heading)) : 0;
        auto matrix = mat4_placement(p, 0, -heading, pitch);
        if (loose) {
            int k=0;
            for (auto axis:{frame.x,frame.y,frame.z}) {
                matrix.m[k++]=float(axis.x);
                matrix.m[k++]=float(axis.y);
                matrix.m[k++]=float(axis.z);
                ++k;
            }
        }
        float opacity = float(std::min(pose->opacity, (range.draw - d) / (range.draw - range.fade)));
        // Keep the source's actual pedal phase, rider clothing, accessories
        // and signal mesh throughout the original visibility range.
        const auto mesh=car.mesh>=0 ? car_base+car.mesh : std::size_t(pose->mesh);
        result.push_back({mesh,matrix,opacity,0,car.paint});
        if (!loose && !a.barrier) {
            // Fleet IDs remain stable across culling and marker insertion.
            const auto vehicle=static_cast<std::uint32_t>(&a-traffic.actors().data());
            result.back().part={{traffic.generation(),vehicle,TrafficVehicle,1},static_cast<std::uint32_t>(mesh)};
        }
        if (!loose && a.half_w>=.5)
            sample_motor_visuals(result.back(),a,time,d,car.mesh>=0 ? cars::bodies[car.mesh%cars::Count].wheel : 0);
        if (hints && !pose->orientation) {
            const auto count=result.size();
            cue(result, camera, rider, a, *pose, p, time, d, opacity);
            if(work && result.size()!=count) work->cue_visible=true;
        }
    }
    return result;
}
} // namespace forzero
