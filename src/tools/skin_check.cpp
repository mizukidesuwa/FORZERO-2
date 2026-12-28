#include "race/skin.hpp"
#include "render/rider_pose_builder.hpp"
#include "render/skin_mesh.hpp"
#include "render/mesh_pack.hpp"
#include "core/json.hpp"
#include <iostream>
#include <fstream>

namespace fs=std::filesystem;
using namespace forzero;
namespace {
void check(bool ok,const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
void reject(const std::string& raw) {
    try { parse_skin(raw); }
    catch(const std::exception&) { return; }
    throw std::runtime_error("accepted unsafe model "+raw);
}
void pose_checks(const RiderSkin& skin) {
    for(bool trail:{false,true}){
        Rider r{};
        r.vehicle=trail?VehicleId::Trail:VehicleId::Bike;
        RiderLimbsMesh mesh;
        std::vector<float> previous;
        for(int i=0;i<8;i++){
            r.pedal_phase=.15+i*.4;r.travel=i*.3;r.tuck=i*.1;r.lean=i*.03;
            auto steer=mat4_placement({},0,i*.025);
            build_skin_mesh(mesh,skin,r,steer,trail,.06);
            check(int(mesh.indices.size())==3*(skin.triangles+(trail?0:184)),"draw count "+skin.id);
            for(auto k:mesh.indices)check(k<mesh.vertices.size()/11,"index");
            for(auto f:mesh.vertices)check(std::isfinite(f),"non-finite vertex");
            if(skin.id=="sunset"){
                check(mesh.vertices!=previous,"motion");
                previous=mesh.vertices;
            }
            CameraFrame cam;
            cam.back={-1,0,0};cam.up={0,1,0};cam.right={0,0,1};
            cam.tan_half_fov_x=i%2?.32:1;
            cam.tan_half_fov_y=.56;
            r.brake=i*.1; r.throttle=1-r.brake; r.steering=.2*i-.7;
            for(auto model:{&skin,static_cast<const RiderSkin*>(nullptr)}) {
                auto root=build_grip_mesh(mesh,model,r,cam,{.43,1.052,.238},.08);
                check(std::abs(root.m[12]-.67)<1e-6,"local handlebar depth");
                for(auto k:mesh.indices)check(k<mesh.vertices.size()/11,"grip index");
                for(auto f:mesh.vertices)check(std::isfinite(f),"grip vertex");
            }
        }
    }
}
void feedback_checks() {
    // Source values from createRideFeedback(true) on consecutive render frames.
    Rider r;
    r.speed=8;r.surface_kind="gravel";r.contact_impulse=.72;r.roughness=.9;r.crash_time=.3;
    GripFeedback f;
    f.update(r,1./60);
    check(std::abs(f.vibration-.0052254645625754775)<1e-14 && std::abs(f.compression-.0154512)<1e-14,
          "gravel pulse and edge compression");
    r.crash_time=0;r.has_terrain_contact=true;r.terrain_contact.front=false;
    r.terrain_contact.rear_surface="gravel";r.roughness=.2;r.landing_impulse=.81;
    f.update(r,1./90);
    check(std::abs(f.vibration+.000438861392054981)<1e-14 && std::abs(f.compression-.02997)<1e-14,
          "airborne front and landing");
    r.has_suspension=true;r.suspension.front.travel=.052;
    f.update(r,1./90);
    check(std::abs(f.compression-.037)<1e-14,"suspension response");
    CameraFrame cam;
    cam.back={-1,0,0};cam.up={0,1,0};cam.right={0,0,1};
    cam.tan_half_fov_x=1;cam.tan_half_fov_y=.56;
    RiderLimbsMesh mesh;
    auto a=build_grip_mesh(mesh,nullptr,r,cam,{.43,1.052,.238},.03);
    const auto before=mesh.vertices;
    auto b=build_grip_mesh(mesh,nullptr,r,cam,{.43,1.052,.238},.03,{},nullptr,f);
    check(std::abs((b.m[13]-a.m[13])-(f.compression*.64+f.vibration*.4))<1e-7 &&
          mesh.vertices!=before,"impact heave and forearm flex");
}

void check_mesh_valid(const RiderLimbsMesh& mesh,const std::string& label) {
    check(!mesh.vertices.empty() && mesh.vertices.size()%11==0,label+" vertices");
    check(!mesh.indices.empty() && mesh.indices.size()%3==0,label+" indices");
    const std::size_t vcount=mesh.vertices.size()/11;
    for(auto f:mesh.vertices)check(std::isfinite(f),label+" finite");
    for(auto idx:mesh.indices)check(idx<vcount,label+" index range");
}

void rider_pose_checks(const SkinPtr& skin) {
    // Exercise the live view without a graphics device. A wheel's local up
    // must cancel the rolling phase before the contact patch is flattened.
    {
        Rider r{};
        r.has_terrain_contact = r.has_suspension = true;
        r.suspension.front.travel = .025;
        r.speed = 12.;
        r.travel = 25.;
        r.steering = -.8;
        r.pedal_phase = -.9;
        SupportMotion m{};
        m.bank = -.55;
        m.look = -.8;
        m.front = .8;
        m.rear = .2;
        RiderPackLayout pack{};
        pack.has_trail_pack = true;
        RiderDrawList draws;
        RiderSceneInput in{};
        in.rider = &r;
        in.motion = &m;
        RiderPoseBuilder builder;
        for (bool trail : {false, true}) {
            r.vehicle = trail ? VehicleId::Trail : VehicleId::Bike;
            m.push = 1.;
            m.brace = 0.;
            auto drive = solve_rider_kinematics(r, trail, &m);
            m.push = 0.;
            m.brace = 1.;
            auto brake = solve_rider_kinematics(r, trail, &m);
            const Vec3 shoulder{0., 1.34, 0.};
            check(mat4_transform_point(drive.body_pose, shoulder).x >
                  mat4_transform_point(brake.body_pose, shoulder).x + .07, "shoulder transfer");
            check(brake.head_pose.m != brake.body_pose.m, "independent head");
            const auto steer = mat4_placement({}, 0., .2);
            for (double side : {-1., 1.}) {
                const auto target = mat4_multiply(trail_support_pitch(.08), steer);
                auto arm = solve_trail_arm(side, target, brake.body_pose);
                const auto wrist = mat4_transform_point(trail_support_pitch(-.08),
                    {arm.wrist.x + kTrailMount.x, arm.wrist.y + kTrailMount.y, arm.wrist.z});
                const auto grip = mat4_transform_point(steer, {kTrailGripBase.x, kTrailGripBase.y, side*kTrailGripBase.z});
                check(std::hypot(wrist.x-grip.x, wrist.y-grip.y, wrist.z-grip.z) < 1e-6, "grip closure");
                Vec3 rest{kTrailFootrest.x, kTrailFootrest.y, side*kTrailFootrest.z};
                auto foot = mat4_transform_point(trail_support_pitch(-.08), rest);
                check(std::hypot(foot.x-rest.x, foot.y-rest.y, foot.z-rest.z)<1e-6, "footrest axis");
            }
            in.player_skin = skin.get();
            builder.build(in, pack, draws);
            check_mesh_valid(draws.player_limbs, "live skin");
            auto vertices = draws.player_limbs.vertices;
            auto capacity = draws.player_limbs.vertices.capacity();
            builder.build(in, pack, draws);
            check(draws.player_limbs.vertices == vertices && draws.player_limbs.vertices.capacity() == capacity,
                  "paused redraw");
            int tyres = 0;
            for (auto& draw : draws.opaque_draws) if (draw.tyre[3] > 0.f) {
                const auto& t = draw.tyre;
                check(draw.part.deformation==gpu::Deformation::VertexShader &&
                      draw.part.key.domain==LocalRider, "wheel shader deformation tracked");
                check(t[3] < .02f && std::abs(t[0]*t[0]+t[1]*t[1]-1.) < 1e-6, "bounded wheel pressure");
                const auto hub = mat4_transform_point(draw.model, {});
                const auto up = mat4_transform_point(draw.model, {t[0], t[1], 0.});
                check(up.y - hub.y > .999, "wheel contact stays below hub");
                ++tyres;
            }
            check(tyres == 2, "two loaded wheels");
            in.motion = nullptr;
            builder.build(in, pack, draws);
            for (auto& draw : draws.opaque_draws) check(draw.tyre[3] == 0.f, "no inferred playback load");
            in.motion = &m;
        }
        RiderFeedback feedback;
        feedback.motion = m;
        r.has_terrain_contact = false;
        feedback.step(r, SimParams{});
        check(feedback.motion.brace == 0. && feedback.motion.front == 0., "relocation clears load");
    }
    // 1. Unified 2-bone IK & default rider kinematics (bike + trail, no GPU/SDL3)
    {
        const Vec3 hip{-0.222,0.990,0.109}, ankle{-0.15,0.42,0.146};
        const Vec3 knee=solve_leg_ik(hip,ankle);
        const double upper_len=std::hypot(knee.x-hip.x,knee.y-hip.y);
        const double lower_len=std::hypot(ankle.x-knee.x,ankle.y-knee.y);
        check(std::abs(upper_len-kLegUpper)<1e-6 && std::abs(lower_len-kLegLower)<1e-6,"leg 2-bone IK lengths");

        const Vec3 sh{0.04,1.30,0.16}, wr{0.42,1.05,0.28};
        const Vec3 el=solve_arm_ik(sh,wr,1.0);
        const double u_arm=std::hypot(el.x-sh.x,el.y-sh.y,el.z-sh.z);
        const double l_arm=std::hypot(wr.x-el.x,wr.y-el.y,wr.z-el.z);
        check(std::abs(u_arm-kArmUpper)<1e-6 && std::abs(l_arm-kArmLower)<1e-6,"arm 2-bone IK lengths");

        for (double side : {-1., 1.}) for (int i=0; i<24; ++i) {
            const double phase = i * kPi / 12.;
            const Vec3 pedal = bicycle_pedal(side, phase);
            const double top = pedal.y + .5*kPedalSize.y;
            const double lift = .095*std::max(0., -side*std::cos(phase));
            for (double foot : {0., .35, .8, 1.}) {
                const auto planted = bicycle_sole_target(pedal, side, foot, false, phase);
                const auto walked = bicycle_sole_target(pedal, side, foot, true, phase);
                check(std::abs(planted.y-top*(1.-foot)) < 1e-8, "pedal to ground contact");
                check(std::abs(walked.y-planted.y-lift*foot) < 1e-8 && walked.y >= -1e-8,
                      "reverse sole clearance");
            }
            check(std::abs(bicycle_sole_pitch(phase, 1., .19)) < 1e-8, "planted skin shoe is level");
            check(std::abs(bicycle_sole_pitch(phase, 0., .19)-(.19+.12*std::sin(phase)-.07)) < 1e-8,
                  "pedalling keeps skin angle");
        }

        RiderLimbsBuilder builder;
        std::vector<float> prev_bike;
        for(int i=0;i<6;++i) {
            Rider r{};
            r.vehicle=VehicleId::Bike;
            r.pedal_phase=0.3*i; r.travel=0.5*i; r.tuck=0.12*i; r.stand=i==3?0.6:0.0;
            r.speed=i==4?-0.35:6.0; r.foot_step=i==5?0.8:0.0; r.lean=0.05*i;
            const Mat4 steer=mat4_multiply(mat4_placement({0.483,0.756,0.0},0.0,-0.253*(i*0.15-0.3)),
                                           mat4_placement({-0.483,-0.756,0.0}));
            const auto& m=builder.build(r,steer);
            check_mesh_valid(m,"default bike limbs");
            check(m.vertices!=prev_bike,"default bike motion");
            prev_bike=m.vertices;

            // Default limbs and custom skin share the exact same bicycle body_pose solver
            RiderLimbsMesh skin_m;
            build_skin_mesh(skin_m,*skin,r,steer,false,0.0);
            for(std::size_t k=0;k<16;++k)
                check(std::abs(m.body_pose.m[k]-skin_m.body_pose.m[k])<1e-6,"unified body_pose parity");
        }

        std::vector<float> prev_trail;
        for(double turn:{-1.0,0.0,1.0}) {
            for(double pitch:{-0.155,0.0,0.165}) {
                const Mat4 steer=mat4_multiply(mat4_placement({0.48,0.67,0.0},0.0,-0.25*turn),
                                               mat4_placement({-0.48,-0.67,0.0}));
                const auto& m=builder.build_trail(steer,pitch);
                check_mesh_valid(m,"default trail arms");
                check(m.vertices.size()==476*11 && m.indices.size()==660,"trail arms exact topology");
                check(m.vertices!=prev_trail,"trail arms motion");
                prev_trail=m.vertices;
            }
        }
    }

    // 2. Trail suspension pose & draw list
    RiderPackLayout layout{};
    layout.has_trail_pack=true;
    {
        const Mat4 root=mat4_identity();
        Mat4 ch0,sw0;
        compute_trail_suspension(root,0.0,0.0,layout.trail,ch0,sw0);
        for(std::size_t k=0;k<16;++k) {
            check(ch0.m[k]==root.m[k] && sw0.m[k]==root.m[k],"zero suspension identity");
        }
        Mat4 ch1,sw1,ch_clamp,sw_clamp;
        compute_trail_suspension(root,0.08,0.0,layout.trail,ch1,sw1);
        check(ch1.m[1]!=0.0f && sw1.m[1]!=0.0f,"asymmetric suspension pitches chassis and swingarm");
        compute_trail_suspension(root,0.5,-0.5,layout.trail,ch_clamp,sw_clamp);
        Mat4 ch_lim,sw_lim;
        compute_trail_suspension(root,kTrailSuspensionLimit,-kTrailSuspensionLimit,layout.trail,ch_lim,sw_lim);
        for(std::size_t k=0;k<16;++k) {
            check(std::abs(ch_clamp.m[k]-ch_lim.m[k])<1e-6 && std::abs(sw_clamp.m[k]-sw_lim.m[k])<1e-6,
                  "suspension travel clamped");
        }

        Rider r{};
        r.vehicle=VehicleId::Trail;
        r.position={10.0,1.0,-5.0}; r.speed=12.0; r.travel=25.0; r.steering=0.3;
        r.foot_step=0.75; // ceil(0.75 * 5) = 4 -> trail_rider_4
        r.has_suspension=true;
        r.suspension.front.travel=0.07;
        r.suspension.rear.travel=0.02;

        RiderPoseBuilder pose_builder;
        RiderDrawList dl;
        RiderSceneInput in{};
        in.rider=&r;
        in.brake_pitch=0.05;
        pose_builder.build(in,layout,dl);
        check(dl.player_is_trail && dl.opaque_draws.size()==8,"trail stock draw count");
        check_mesh_valid(dl.player_limbs,"trail player limbs");
        bool saw_foot4=false,saw_swing=false,saw_limbs=false;
        for(const auto& item:dl.opaque_draws) {
            if(item.part_name && std::string_view(item.part_name)=="trail_rider_4")saw_foot4=true;
            if(item.part_name && std::string_view(item.part_name)=="trail_swing")saw_swing=true;
            if(item.dynamic_slot==RiderDynamicSlot::PlayerLimbs)saw_limbs=true;
        }
        check(saw_foot4 && saw_swing && saw_limbs,"trail foot pose, swingarm and dynamic arms");
        check(dl.player_chassis.m[13]!=dl.player_root.m[13] || dl.player_chassis.m[1]!=dl.player_root.m[1],
              "trail chassis displaced by suspension");
        check(std::isfinite(dl.front_lamp_world.x) && std::isfinite(dl.rear_lamp_world.x),"trail lamp anchors");

        // With custom skin on trail: stock trail_rider_4 replaced by full skin mesh
        in.player_skin=skin.get();
        pose_builder.build(in,layout,dl);
        check(dl.opaque_draws.size()==7 && int(dl.player_limbs.indices.size())==3*skin->triangles,
              "trail custom skin replaces stock rider torso");
    }

    // 3. Street rider pose generation (mixed bike + trail, custom skin, paint, cap at 3, hide_player)
    {
        Rider player{};
        player.vehicle=VehicleId::Bike;
        player.position={0.0,0.0,0.0}; player.speed=8.0;

        StreetActors street;
        RoadRider p0{};
        p0.identity={7,1,NetworkRider,0};
        p0.vehicle=VehicleId::Bike; p0.position={4.0,0.0,2.0}; p0.speed=9.0; p0.travel=14.0; p0.steering=0.2;
        p0.paint[0]=0.2f; p0.paint[1]=0.8f; p0.paint[2]=0.4f;
        RoadRider p1{};
        p1.identity={8,2,NetworkRider,0};
        p1.vehicle=VehicleId::Trail; p1.position={8.0,0.0,-3.0}; p1.speed=15.0; p1.travel=40.0; p1.steering=-0.4;
        p1.motion.front=0.06; p1.motion.rear=0.03; p1.motion.foot=0.4; // ceil(0.4*5)=2
        p1.paint[0]=0.9f; p1.paint[1]=0.2f; p1.paint[2]=0.1f;
        RoadRider p2{};
        p2.identity={9,3,NetworkRider,0};
        p2.vehicle=VehicleId::Bike; p2.position={-5.0,0.0,6.0}; p2.speed=7.0; p2.travel=9.0;
        p2.skin=skin;
        RoadRider p3{};
        p3.vehicle=VehicleId::Bike; p3.position={12.0,0.0,1.0};
        street.riders={p0,p1,p2,p3};

        RiderPoseBuilder pose_builder;
        RiderDrawList dl;
        RiderSceneInput in{};
        in.rider=&player;
        in.street=&street;
        pose_builder.build(in,layout,dl);
        check(dl.street_count==RiderDrawList::kMaxStreetRiders,"street riders capped at 3");
        for(std::size_t i=0;i<dl.street_count;++i) {
            check_mesh_valid(dl.street_limbs[i],"street peer "+std::to_string(i));
        }
        check(int(dl.street_limbs[2].indices.size())==3*(skin->triangles+184),"street peer custom skin mesh");
        bool saw_p0_paint=false,saw_p1_trail_rider=false,saw_p2_slot=false;
        for(const auto& item:dl.opaque_draws) {
            if(item.part_name && std::string_view(item.part_name)=="bike_frame" && item.has_paint &&
               std::abs(item.paint_rgb[1]-0.8f)<1e-6f) saw_p0_paint=true;
            if(item.part_name && std::string_view(item.part_name)=="trail_rider_2") saw_p1_trail_rider=true;
            if(item.dynamic_slot==RiderDynamicSlot::StreetPeer2) saw_p2_slot=true;
        }
        check(saw_p0_paint && saw_p1_trail_rider && saw_p2_slot,"street peer paint, trail pose and dynamic slots");

        auto peer_part=[&](RiderPart role) {
            for(const auto& draw:dl.opaque_draws)
                if(draw.part.key.domain==NetworkRider && draw.part.key.object==1 &&
                   draw.part.key.part==static_cast<std::uint16_t>(role)) return draw.part;
            throw std::runtime_error("Missing peer motion part");
        };
        const auto rear=peer_part(RiderPart::RearWheel);
        const auto front=peer_part(RiderPart::FrontWheel);
        const auto limbs=peer_part(RiderPart::Limbs);
        check(rear.key!=front.key && rear.source==front.source,"shared wheel mesh retains two roles");
        check(limbs.deformation==gpu::Deformation::Generated && !limbs.corresponding_vertices,
              "generated limbs reject unverified vertex correspondence");
        std::swap(street.riders[0],street.riders[2]);
        pose_builder.build(in,layout,dl);
        check(peer_part(RiderPart::Limbs)==limbs && peer_part(RiderPart::RearWheel)==rear,
              "peer upload slot change preserves identity");
        ++street.riders[2].identity.generation;
        pose_builder.build(in,layout,dl);
        check(peer_part(RiderPart::RearWheel).key!=rear.key,"reused seat breaks history");

        // hide_player suppresses player draws but preserves street riders
        const std::size_t total_with_player=dl.opaque_draws.size();
        street.hide_player=true;
        pose_builder.build(in,layout,dl);
        check(dl.player_hidden && dl.opaque_draws.size()<total_with_player && dl.street_count==3,
              "hide_player hides player while keeping street peers");
        for(const auto& item:dl.opaque_draws) {
            check(item.dynamic_slot!=RiderDynamicSlot::PlayerLimbs,"no player limbs when hidden");
        }
    }

    // 4. Close-range ghost fade-out & first-person grips shadow/main split
    {
        Rider player{};
        player.vehicle=VehicleId::Bike;
        player.position={10.0,2.0,20.0}; player.speed=10.0; player.travel=30.0;
        CameraFrame cam{};
        cam.eye={10.0,3.2,20.0}; cam.back={-1.0,0.0,0.0}; cam.up={0.0,1.0,0.0}; cam.right={0.0,0.0,1.0};
        cam.tan_half_fov_x=0.95; cam.tan_half_fov_y=0.56;

        RiderPoseBuilder pose_builder;
        RiderDrawList dl;
        for(bool ghost_trail:{false,true}) {
            GhostPose ghost{};
            ghost.vehicle=ghost_trail?VehicleId::Trail:VehicleId::Bike;
            ghost.position=player.position;
            ghost.speed=10.0; ghost.travel=30.0; ghost.steering=0.15;
            ghost.motion.front=0.05; ghost.motion.rear=0.02; ghost.motion.foot=0.2;

            const VehicleMetrics& gm=ghost_trail?layout.trail:layout.bike;
            const double length=gm.front.x-gm.rear.x+2.0*gm.tyre_radius;

            // Third-person at 0 separation: never fades out
            RiderSceneInput in{};
            in.rider=&player; in.cam=&cam; in.ghost=&ghost; in.first_person=false;
            pose_builder.build(in,layout,dl);
            check(dl.ghost_visible && dl.ghost_opacity==1.0f &&
                  dl.ghost_draws.size()==(ghost_trail?8u:7u) && !dl.draw_grips,
                  "third-person ghost full opacity at zero separation");
            check_mesh_valid(dl.ghost_limbs,"third-person ghost limbs");
            check(dl.ghost_draws.front().part.key.domain==TimedGhost &&
                  dl.opaque_draws.front().part.key.domain==LocalRider,
                  "coincident ghost and local rider remain distinct");

            // First-person at 0 separation & at exact vehicle length: completely faded out
            in.first_person=true;
            pose_builder.build(in,layout,dl);
            check(!dl.ghost_visible && dl.ghost_opacity==0.0f && dl.ghost_draws.empty(),
                  "first-person ghost hidden at zero separation");
            check(dl.draw_grips,"first-person grips active");
            check_mesh_valid(dl.player_grips,"first-person grips mesh");
            for(const auto& item:dl.opaque_draws) {
                check(item.shadow_pass && !item.main_pass,"first-person player casts shadow only");
            }

            check(compute_close_range_ghost_opacity({0.0,0.0,0.0},{length,0.0,0.0},ghost_trail,layout)==0.0f,
                  "exact vehicle length boundary opacity is zero");
            ghost.position={player.position.x+length*0.999,player.position.y,player.position.z};
            pose_builder.build(in,layout,dl);
            check(!dl.ghost_visible && dl.ghost_opacity==0.0f && dl.ghost_draws.empty(),
                  "first-person ghost hidden within vehicle length");

            // Mid-range smoothstep: separation = 1.5 * length -> t = 0.5 -> opacity = 0.5
            ghost.position={player.position.x+1.5*length,player.position.y,player.position.z};
            pose_builder.build(in,layout,dl);
            check(dl.ghost_visible && std::abs(dl.ghost_opacity-0.5f)<1e-6f &&
                  dl.ghost_draws.size()==(ghost_trail?8u:7u),
                  "first-person ghost mid-range smoothstep fade");

            // Far range: separation = 2.5 * length -> opacity = 1.0
            ghost.position={player.position.x+2.5*length,player.position.y,player.position.z};
            pose_builder.build(in,layout,dl);
            check(dl.ghost_visible && dl.ghost_opacity==1.0f,"first-person ghost full opacity when far");
        }

        // Empty workbench hides bike rider and grips
        RiderPackLayout empty_bike=layout;
        empty_bike.has_player_bike_style=true;
        empty_bike.player_bike_empty=true;
        empty_bike.player_bike_parts=BikePartFlags{};
        empty_bike.player_bike_parts.frame=false;
        empty_bike.player_bike_parts.steering=false;
        empty_bike.player_bike_parts.fork_lower=false;
        empty_bike.player_bike_parts.wheel=false;
        RiderSceneInput empty_in{};
        empty_in.rider=&player; empty_in.cam=&cam; empty_in.first_person=true;
        pose_builder.build(empty_in,empty_bike,dl);
        check(dl.opaque_draws.empty() && !dl.draw_grips,"empty workbench suppresses player bike and grips");
    }

    // 5. RidePose sub-step interpolation
    {
        RidePose rp;
        Rider r{};
        r.position={0.0,1.0,0.0}; r.heading=kPi-0.1; r.lean=0.1; r.travel=10.0;
        rp.before_step(r);
        r.position={2.0,1.0,0.0}; r.heading=-kPi+0.1; r.lean=0.3; r.travel=12.0;
        const Rider& mid=rp.sample(r,0.5);
        check(std::abs(mid.position.x-1.0)<1e-9 && std::abs(mid.lean-0.2)<1e-9 &&
              std::abs(mid.travel-11.0)<1e-9 && std::abs(std::cos(mid.heading)+1.0)<1e-6,
              "RidePose sub-step interpolation and angle wrap");
        // Teleport >= 6m snaps directly to latest pose
        r.position={20.0,1.0,0.0};
        const Rider& snapped=rp.sample(r,0.5);
        check(std::abs(snapped.position.x-20.0)<1e-9,"RidePose teleport snap");
    }
}
}
int main(int argc,char** argv) try {
    feedback_checks();
    if(argc==2) {
        std::ifstream in(fs::path(reinterpret_cast<const char8_t*>(argv[1])),std::ios::binary);
        auto s=parse_skin(std::string(std::istreambuf_iterator<char>(in),{}));
        pose_checks(*s);
        rider_pose_checks(s);
        std::cout<<s->hash<<" "<<s->triangles<<" triangles\n";return 0;
    }
    auto root=parse_json_file("tools/skin/reference.json");
    for(auto& test:root.as_array()){
        const auto input=to_json_string(test.at("input"));
        auto s=parse_skin(input);
        check(s->hash==test.at("hash").as_string(),s->id+" hash "+s->hash);
        check(s->triangles==test.at("triangles").as_int(),s->id+" triangle count");
        check(parse_skin(s->json)->hash==s->hash,"roundtrip");
        check(parse_skin("外部回复\n"+input+"\n结束")->hash==s->hash,"fenced");
        check(parse_skin("{\"confidence\":1,\"spec\":"+input+"}")->hash==s->hash,"proposal");
        pose_checks(*s);
    }
    const std::string prefix=R"({"schemaVersion":2,"id":"safe","base":{"kind":"robot"},)";
    for(auto raw:{R"("url":"abc")",R"("unknown":1)",R"("triangleBudget":2)",R"("paint":{"head":"missing"})",
        R"("parts":[{"id":"head","primitive":"mesh","vertices":[[0,0,0],[0,1,0],[0,2,0]],"faces":[[0,1,2]],"material":"ink"}])",
        R"("joints":[{"id":"x","parent":"x","axis":"x","pivot":[0,1,0],"amount":0.1}])",
        R"("parts":[{"id":"a","mirror":"a","primitive":"box","material":"ink","size":[0.1,0.1,0.1],"center":[0,1,0]}])",
        R"("parts":[{"id":"a","primitive":"box","material":"ink","size":[0.1,0.1,0.1],"center":[0,2.5,0]}])",
        R"("allowedVehicles":["bike","bike"])"})reject(prefix+raw+"}");
    reject(std::string(131073,' '));reject(R"({"schemaVersion":2,"id":"default","base":{}})");
    auto one=parse_skin(prefix+R"("allowedVehicles":["bike"],"parts":[{"id":"a","mirror":"b","primitive":"box","material":"ink","size":[0.1,0.1,0.1],"center":[0,1,0.17]}]})");
    check(one->bike&&!one->trail&&one->triangles==896,"vehicle or mirror");
    auto temp=fs::temp_directory_path()/("forzero-skin-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(temp),"test folder");
    SkinStudio ui;
    ui.load(temp);
    ui.inspect(to_json_string(root.arr_val.at(1).at("input")));
    ui.select("upgrade");
    check(ui.preview()&&ui.preview()->version==2&&ui.preview()->id=="leaf-v2","legacy upgrade "+ui.page().body);
    ui.cancel();
    ui.import_file("tools/skin/example.json");
    check(ui.preview()&&!ui.active(),"preview");
    auto original=ui.preview();
    rider_pose_checks(original);
    ui.select("freeze");
    check(ui.frozen() && ui.angle()==0,"freeze pose");
    for(int i=0;i<6;++i) {
        check(ui.angle()==i,"view selection");
        auto view=project_skin(*original,false,skin_angles[i],.7,i==5,200,180);
        check(!view.empty(),"missing angle");
        for(auto v:view)check(v.x>=-.001 && v.x<=200.001 && v.y>=-.001 && v.y<=180.001,"cropped view");
        ui.select("angle");
    }
    check(ui.angle()==0 && ui.frozen(),"frozen turntable wraps");
    ui.select("freeze");
    for(int i=0;i<6;++i)ui.select("angle");
    check(!ui.frozen() && ui.angle()==-1,"resume turntable");
    for(bool trail:{false,true}){
        const auto pack=load_mesh_pack(trail?"assets/vehicles/trail.fzmesh":"assets/maps/bloomsbury/scene.fzmesh");
        const auto prefix=std::string(trail?"trail_":"bike_");
        const auto view=project_skin(*original,trail,skin_angles[1],.7,false,200,180,&pack);
        size_t expected=3*(original->triangles+(trail?0:184));
        for(auto suffix:{"frame","steering","fork_lower","wheel","wheel","swing"}) {
            if(!trail && std::string_view(suffix)=="swing")continue;
            auto piece=pack.find(prefix+suffix);
            check(piece && !piece->indices.empty(),"missing vehicle mesh "+prefix+suffix);
            expected+=piece->indices.size();
        }
        check(view.size()==expected,"vehicle and both wheels, no stock rider");
        for(auto v:view)check(v.x>=-.001 && v.x<=200.001 && v.y>=-.001 && v.y<=180.001,"cropped vehicle");
        auto image=render_skin_sheet(*original,trail,&pack);
        for(int tile=0;tile<6;++tile) {
            int pixels=0;
            for(int y=0;y<skin_tile;y++)for(int x=0;x<skin_tile;x++) {
                int p=4*((tile/3*skin_tile+y)*3*skin_tile+tile%3*skin_tile+x);
                pixels+=image[p]!=image[0];
            }
            check(pixels>1000,"empty sheet tile");
        }
    }
    ui.select("pin");ui.select("locks");ui.select("lock:body");ui.select("locks");
    auto draft=parse_json_file("tools/skin/example.json");
    draft.set("palette",JsonValue::make_object({{"coat",JsonValue::make_string("#101010")}}));
    ui.inspect(to_json_string(draft));
    check(ui.preview()==original&&ui.page().body.find("锁定")!=std::string::npos,"locked palette");
    ui.select("edit");
    check(fs::exists(temp/"skins"/"exports"/"edit-sunset-zh.txt"),"revision prompt");
    ui.select("locks");ui.select("clear");ui.select("locks");ui.inspect(to_json_string(draft));
    check(ui.preview()!=original,"unlocked revision");
    ui.select("compare");
    check(ui.preview()==original,"original comparison");
    ui.select("compare");ui.select("release");
    ui.select("apply");ui.rename("新名字");
    ui.load(temp);check(ui.active()&&ui.active()->label=="新名字","restore");
    ui.inspect("bad");check(ui.preview()==ui.active(),"atomic invalid import");
    ui.select("export");ui.select("template");
    auto folder=temp/"skins"/"exports";
    check(fs::exists(folder/("skin-sunset-"+ui.active()->hash+".json"))&&fs::exists(folder/"zh-high.txt"),"export");
    ui.select("delete");check(bool(ui.active()),"confirm");
    ui.select("delete");ui.load(temp);
    check(!ui.active(),"remove");
    fs::remove_all(temp);
    std::cout<<"[PASS] "<<root.arr_val.size()<<" legacy and QSS models, hashes, geometry, animation, invalid imports, library and exports\n";
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
