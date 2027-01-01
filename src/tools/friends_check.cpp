#include "online/friends.hpp"
#include "world/map_library.hpp"
#include "world/map_limits.hpp"
#include "world/traffic.hpp"
#include "online/friends_memory_transport.hpp"
#include "race/workshop_network.hpp"
#include "race/activities.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace forzero;
using namespace std::chrono_literals;

void check(bool ok, const std::string& detail) {
    if (!ok) throw std::runtime_error(detail);
}

struct Client {
    FriendsRoom room;
    TimeTrialSession trial;
    Rider rider;

    Client() = default;
    Client(std::shared_ptr<FriendsTransport> transport, std::shared_ptr<FriendsClock> clock)
        : room(std::move(transport), std::move(clock)) {}

    bool enabled(const BudgetContext& ctx, const std::string& id) const {
        for (const auto& row : room.page(ctx).rows) if (row.id == id) return row.enabled;
        return false;
    }

    // Use real timing gates and the isolated race timer, with synthetic crossings.
    void finish(MapWorldQuery& world, double interval) {
        const auto& route = trial.active_route();
        while (trial.phase() == TrialPhase::Countdown)
            trial.step(rider.position, rider, world, 1000. / 120);
        for (int i = route.first_timed_gate(); i < int(route.gates.size()); ++i) {
            const auto& gate = route.gates[i];
            const auto p = gate.pos, f = gate.forward;
            rider.position = {p.x + .1 * f.x, p.y + gate.rise, p.z + .1 * f.z};
            check(trial.step({p.x - .1 * f.x, p.y + gate.rise, p.z - .1 * f.z}, rider, world, interval).gate_crossed,
                  "missed gate");
        }
        check(trial.phase() == TrialPhase::Finished && trial.last_record() && !trial.pb_record(), "isolated race");
    }
};

struct VirtualEnv {
    std::shared_ptr<friends_test::MemoryNetworkHub> hub = std::make_shared<friends_test::MemoryNetworkHub>();
    std::shared_ptr<friends_test::VirtualFriendsClock> clock = std::make_shared<friends_test::VirtualFriendsClock>();

    std::unique_ptr<Client> make_client() const {
        return std::make_unique<Client>(hub->make_transport(), clock);
    }
};

template <size_t N>
struct RoomGroup {
    VirtualEnv env;
    std::array<std::unique_ptr<Client>, N> clients;

    RoomGroup() {
        for (auto& c : clients) c = env.make_client();
    }

    Client& operator[](size_t i) { return *clients[i]; }

    template <class CtxFn>
    void tick_all(CtxFn&& ctx_for) {
        for (size_t i = 0; i < N; ++i)
            clients[i]->room.update(ctx_for(i), clients[i]->rider, clients[i]->trial);
    }

    template <class CtxFn, class Pred>
    void pump_until(CtxFn&& ctx_for, Pred&& pred, const std::string& why, int max_steps = 400, int step_ms = 20) {
        for (int step = 0; step < max_steps; ++step) {
            tick_all(ctx_for);
            if (pred()) return;
            env.clock->advance_ms(step_ms);
        }
        for (size_t i = 0; i < N; ++i)
            std::cerr << "[seat " << i << "] " << clients[i]->room.page(ctx_for(i)).body << "\n";
        throw std::runtime_error(why);
    }

    template <class CtxFn>
    void advance_to(CtxFn&& ctx_for, FriendsTime target, int step_ms = 100) {
        while (env.clock->now() < target) {
            const auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(target - env.clock->now()).count();
            env.clock->advance_ms(std::min<std::int64_t>(step_ms, rem));
            tick_all(ctx_for);
        }
    }

    template <class CtxFn>
    void advance_by(CtxFn&& ctx_for, int total_ms, int step_ms = 50) {
        advance_to(ctx_for, env.clock->now() + std::chrono::milliseconds(total_ms), step_ms);
    }
};

std::pair<std::string, std::uint16_t> parse_invite_addr(const std::string& invite, std::string& code) {
    check(invite.starts_with("FZ2-4 "), "invite prefix");
    const auto colon = invite.find(':', 6);
    const auto hash = invite.find('#', colon);
    check(colon != std::string::npos && hash != std::string::npos, "invite shape");
    code = invite.substr(hash + 1);
    int port = 0;
    const auto [ptr, ec] = std::from_chars(invite.data() + colon + 1, invite.data() + hash, port);
    check(ec == std::errc{} && ptr == invite.data() + hash, "invite port");
    return {invite.substr(6, colon - 6), static_cast<std::uint16_t>(port)};
}

void send_all(FriendsConnection& conn, const std::string& text) {
    size_t offset = 0;
    while (offset < text.size()) {
        size_t written = 0;
        const auto st = conn.send_bytes(text.data() + offset, text.size() - offset, written);
        check(st == FriendsConnection::IoStatus::Ok && written > 0, "raw send");
        offset += written;
    }
}

void test_wire_motion_validation(const BudgetContext& ctx) {
    VirtualEnv env;
    Client host(env.hub->make_transport(), env.clock);
    host.room.select("host", ctx);
    std::string code;
    const auto [ip, port] = parse_invite_addr(host.room.invite(), code);
    auto raw_transport = env.hub->make_transport();

    auto open_raw_peer = [&]() -> std::unique_ptr<FriendsConnection> {
        auto conn = raw_transport->dial(ip, port);
        check(conn != nullptr, "raw dial");
        send_all(*conn, "HELLO7 " + code + " " + ctx.world.campus() + " " + ctx.world.map_revision() + " -\n");
        for (int i = 0; i < 8; ++i) {
            host.room.update(ctx, host.rider, host.trial);
            char buf[4096];
            size_t n = 0;
            conn->recv_bytes(buf, sizeof(buf), n);
            if (host.room.hud().find("2 人") != std::string::npos) return conn;
            env.clock->advance_ms(20);
        }
        throw std::runtime_error("raw peer handshake");
    };

    {
        auto conn = open_raw_peer();
        // Full valid motion extension must round-trip cleanly.
        env.clock->advance_ms(100);
        send_all(*conn, "RIDE 1 1 0 0 1 2 3 0 5 10 0 0 0.5 -0.25 0.1 0.2 1.5 0.05 -0.05 0.4\n");
        host.room.update(ctx, host.rider, host.trial);
        env.clock->advance_ms(150);
        host.room.update(ctx, host.rider, host.trial);
        check(host.room.poses().size() == 1 && host.room.poses().front().motion.pedal == 1.5, "extended pose accepted");
        send_all(*conn, "LEAVE\n");
        host.room.update(ctx, host.rider, host.trial);
        check(host.room.hud().find("1 人") != std::string::npos, "raw peer left cleanly");
    }

    // Malformed or out-of-range motion extensions must be rejected and drop the peer.
    for (const char* bad : {"", "0 0", "0 0 0 0 0 0 0 0 0", "0 0 2 0 0 0 0 0", "0 0 0 0 999 0 0 0"}) {
        auto conn = open_raw_peer();
        send_all(*conn, std::string("RIDE 1 1 0 0 1 2 3 0 5 10 0 0 ") + bad + "\n");
        host.room.update(ctx, host.rider, host.trial);
        check(host.room.hud().find("1 人") != std::string::npos, std::string("invalid motion rejected: ") + bad);
    }
    host.room.leave();
}

void test_map_handshake_and_swap(const BudgetContext& ctx, const BudgetContext& owner, MapWorldQuery& world) {
    MapWorldQuery other("assets/maps/whut/world.fzwq");
    const auto local = load_official_courses(other, "assets/maps/whut/official.json");
    BudgetContext away{other, local, &local.front().route, VehicleId::Bike, {}, false, 0};

    RoomGroup<2> g;
    auto& host = g[0].room;
    auto& guest = g[1].room;
    auto switch_map = [&](const BudgetContext& h, const BudgetContext& v, const std::string& map) {
        for (int i = 0; i < 100; ++i) {
            host.update(h, g[0].rider, g[0].trial);
            guest.update(v, g[1].rider, g[1].trial);
            if (guest.begin_map_load() == map) return;
            g.env.clock->advance_ms(20);
        }
        throw std::runtime_error("map request " + map);
    };

    host.select("host", ctx);
    guest.select("join", away, host.invite());
    switch_map(ctx, away, "bloomsbury");
    check(guest.loading_map() && !guest.accept_map(other) && guest.accept_map(world), "validate before upload");
    guest.map_loaded(away);
    check(!guest.active(), "cancel map transfer");
    g.pump_until([&](size_t) -> const BudgetContext& { return ctx; },
                 [&] { return host.hud().find("1 人") != std::string::npos; }, "release failed map slot");

    guest.select("join", away, host.invite());
    switch_map(ctx, away, "bloomsbury");
    guest.map_loaded(ctx);
    g.pump_until([&](size_t i) -> const BudgetContext& { return i == 0 ? owner : ctx; },
                 [&] { return g[1].enabled(ctx, "ready"); }, "join from other map");

    host.select("ready", owner);
    guest.select("ready", ctx);
    g.pump_until([&](size_t i) -> const BudgetContext& { return i == 0 ? owner : ctx; },
                 [&] { return g[0].enabled(owner, "start"); }, "map ready");

    host.show_maps({{"whut", "武理"}});
    host.select("map:whut", ctx);
    check(host.begin_map_load() == "whut" && host.accept_map(other), "host map selection");
    host.map_loaded(away);
    switch_map(away, ctx, "whut");
    guest.map_loaded(away);
    g.pump_until([&](size_t) -> const BudgetContext& { return away; },
                 [&] { return g[1].enabled(away, "ready"); }, "guest arrived on new map");
    check(g[1].enabled(away, "ready") && !g[0].enabled(away, "start") &&
          guest.page(away).subtitle.find(away.selected->name) != std::string::npos, "map swap invalidates readiness");
    guest.leave();
    host.leave();
}

void test_free_ride_and_skins(const BudgetContext& ctx, const BudgetContext& owner, const SkinPtr& skin) {
    RoomGroup<2> g;
    auto touring = owner;
    touring.selected = nullptr;
    auto visitor = ctx;
    visitor.vehicle = VehicleId::Trail;
    auto& host = g[0].room;
    auto& guest = g[1].room;
    host.set_skin(skin);
    guest.set_skin(skin);
    host.select("host", touring);
    guest.select("join", visitor, host.invite());

    auto ctx_for = [&](size_t i) -> const BudgetContext& { return i == 0 ? touring : visitor; };
    auto roll = [&](double x) {
        g[1].rider.position.x = x;
        g.pump_until(ctx_for, [&] {
            return host.poses().size() == 1 && guest.poses().size() == 1 &&
                   host.poses().front().position.x == x && host.poses().front().vehicle == VehicleId::Trail &&
                   host.poses().front().skin && guest.poses().front().skin && guest.radar().size() == 1;
        }, "mixed vehicle ride without a race");
    };
    roll(3.);
    const auto track=host.poses().front().display_track;
    roll(7.);
    check(track && host.poses().front().display_track==track,"continuous peer track changed identity");
    check(!host.racing() && !guest.take_launch() && g[1].enabled(visitor, "meet"), "free ride started a round");
    guest.leave();
    g.pump_until(ctx_for, [&] { return host.poses().empty() && host.radar().empty(); }, "stale co-rider after leave");
    host.leave();
}

void test_builds_bike_and_trail(const BudgetContext& base_ctx, const BudgetContext& base_owner) {
    // Bike assembly + rain/wind environment sync.
    {
        RoomGroup<2> g;
        auto owner = base_owner;
        auto ctx = base_ctx;
        owner.sky.set(1205, 0, int(SkyMode::Rain), 0);
        owner.sky.wind = {4, 6, true};
        auto kit = split_bike({}, {});
        for (auto& item : kit.items) if (item.mount == "rearTyre") item.key = "race";
        kit.items.push_back({"cog", "stock", 17});
        owner.tuning.assembly = kit;
        owner.tuning.front_brake_share = .65;
        owner.parts = project_assembly(owner.tuning);
        auto& host = g[0].room;
        auto& guest = g[1].room;
        auto ctx_for = [&](size_t i) -> const BudgetContext& { return i == 0 ? owner : ctx; };

        host.select("host", owner);
        guest.select("join", ctx, host.invite());
        g.pump_until(ctx_for, [&] { return g[1].enabled(ctx, "ready"); }, "assembly room");
        check(TrafficCalendar::band(host.environment().minute)==6 &&
              TrafficCalendar::band(guest.environment().minute)==6,"guest must use host commute clock");
        host.select("custom", owner, "0");
        check(!g[0].enabled(owner, "ready"), "extra rear tyre or cog bypassed price");
        host.select("custom", owner, "1500");
        host.select("ready", owner);
        g.pump_until(ctx_for, [&] { return guest.rival() && guest.rival()->tuning == owner.tuning; }, "assembly preview");
        guest.select("ready", ctx);
        g.pump_until(ctx_for, [&] { return g[0].enabled(owner, "start"); }, "assembly agreement");
        host.select("start", owner);
        auto start = host.take_launch();
        check(start && start->setup.tuning == owner.tuning, "host lost assembled drivetrain");
        g[0].trial.start_route(start->setup.route, start->setup.budget, "heavy", start->setup.parts,
                               start->countdown_ticks, false, true);
        g.pump_until(ctx_for, [&] { return guest.racing(); }, "guest assembly start");
        auto opponent = guest.rival();
        auto launch = guest.take_launch();
        check(guest.environment() == owner.sky.at_start() && opponent && opponent->tuning == owner.tuning &&
              launch && launch->setup.tuning == ctx.tuning, "guest lost tuning or wind");
        guest.leave();
        host.leave();
    }

    // Trail assembly: 509 rejected, 510 accepted, invalid rear tyre rejected, cross-vehicle rejected.
    {
        RoomGroup<2> g;
        auto owner = base_owner;
        auto ctx = base_ctx;
        ctx.vehicle = owner.vehicle = VehicleId::Trail;
        g[0].rider.vehicle = g[1].rider.vehicle = VehicleId::Trail;
        auto kit = trail::split({});
        kit.suspension[0] = {-10, 5};
        kit.suspension[1] = {15, -20};
        for (auto& part : kit.items) {
            if (part.mount == "engine") part.key = "torque";
            if (part.mount == "fork") part.key = "soft";
            if (part.mount == "shock") part.key = "stiff";
            if (part.mount == "rearTyre") part.key = "mud";
        }
        kit.engaged = 2;
        kit.items.push_back({"gear2", "stock", 27});
        owner.tuning.assembly = kit;
        owner.tuning.front_brake_share = .6;
        owner.parts = project_assembly(owner.tuning);
        auto& host = g[0].room;
        auto& guest = g[1].room;
        auto ctx_for = [&](size_t i) -> const BudgetContext& { return i == 0 ? owner : ctx; };

        host.select("host", owner);
        guest.select("join", ctx, host.invite());
        g.pump_until(ctx_for, [&] { return g[1].enabled(ctx, "ready"); }, "trail assembly join");
        host.select("custom", owner, "509");
        check(!g[0].enabled(owner, "ready"), "partial motorcycle bill accepted");
        host.select("custom", owner, "510");

        // Invalid mismatched rear tyre and cross-vehicle context must be rejected through FriendsRoom.
        auto bad_tyre = owner;
        bad_tyre.tuning.rear_tyre = "road";
        check(!g[0].enabled(bad_tyre, "ready"), "invalid trail rear tyre accepted");
        auto wrong_vehicle = ctx;
        wrong_vehicle.vehicle = VehicleId::Bike;
        check(!g[1].enabled(wrong_vehicle, "ready") && g[1].enabled(wrong_vehicle, "vehicle"),
              "cross-vehicle trail room accepted bike");

        host.select("ready", owner);
        g.pump_until(ctx_for, [&] { return guest.rival() && guest.rival()->tuning == owner.tuning; },
                     "trail assembly preview");
        guest.select("ready", ctx);
        g.pump_until(ctx_for, [&] { return g[0].enabled(owner, "start"); }, "trail assembly ready");
        host.select("start", owner);
        auto start = host.take_launch();
        check(start && start->setup.tuning == owner.tuning && start->setup.vehicle == ctx.vehicle,
              "lost custom bike at race start");
        g[0].trial.set_vehicle(owner.vehicle);
        g[0].trial.set_tuning(owner.tuning);
        g[0].trial.start_route(start->setup.route, start->setup.budget, "day", start->setup.parts,
                               start->countdown_ticks, false, true);
        g.pump_until(ctx_for, [&] { return guest.racing(); }, "trail guest start");
        auto launch = guest.take_launch();
        check(launch && launch->setup.vehicle == ctx.vehicle && launch->setup.tuning == ctx.tuning &&
              guest.rival() && guest.rival()->tuning == owner.tuning, "mismatched guest setup");
        guest.leave();
        host.leave();
        std::cout << "[PASS] trail builds in a two-player room, 509 rejected, 510 accepted\n";
    }
}

void test_four_player_bo3_and_rematch(MapWorldQuery& world,
                                      const BudgetContext& base_ctx,
                                      const BudgetContext& base_owner,
                                      const CustomRoute& bedford,
                                      const CustomRoute& reverse,
                                      const SkinPtr& skin) {
    RoomGroup<5> g;
    auto ctx = base_ctx;
    auto owner = base_owner;
    auto& host = g[0].room;
    host.set_skin(skin);
    g[1].room.set_skin(skin);
    auto ctx_for = [&](size_t i) -> const BudgetContext& { return i == 0 ? owner : ctx; };

    host.select("host", ctx);
    const auto invitation = host.invite();
    check(invitation.starts_with("FZ2-4 127.0.0.1:"), "default listener must be loopback");
    g[1].room.select("join", ctx, "invalid invitation");
    check(!g[1].room.active(), "invalid invitation");
    auto wrong = invitation;
    wrong.back() = wrong.back() == 'A' ? 'B' : 'A';
    g[1].room.select("join", ctx, wrong);
    g.pump_until(ctx_for, [&] { return !g[1].room.active(); }, "wrong room code");

    host.select("ready", owner);
    check(!host.rival_parts(), "solo lobby has no opponent");
    check(!g[0].enabled(ctx, "start"), "cannot start solo");
    for (int i = 1; i < 4; ++i) {
        g[i].room.select("join", ctx, invitation);
        g.pump_until(ctx_for, [&] { return g[i].enabled(ctx, "ready"); }, "join");
        g[i].room.select("ready", ctx);
    }
    g.pump_until(ctx_for, [&] {
        return g[0].enabled(ctx, "start") && host.hud().find("4 人") != std::string::npos;
    }, "everyone ready");
    g.pump_until(ctx_for, [&] {
        return host.rival_parts() == ctx.parts && g[2].room.rival_parts() == owner.parts;
    }, "prepared builds");
    g[4].room.select("join", ctx, invitation);
    g.pump_until(ctx_for, [&] { return !g[4].room.active(); }, "fifth rider rejected");
    check(g[4].room.page(ctx).body.find("四人") != std::string::npos, "full room feedback");

    ctx.selected = &bedford;
    owner.selected = &bedford;
    host.select("import", ctx, bedford.route_code + "\r\n");
    host.select("custom", ctx, "0");
    g.pump_until(ctx_for, [&] {
        return g[2].room.cap() == 0 && !g[0].enabled(owner, "ready") && g[1].enabled(ctx, "ready");
    }, "zero budget");
    for (const char* invalid : {"-1", "20-3", "1-", "20a", "2147483648", "1-2-3", ""}) {
        host.select("custom", ctx, invalid);
        check(host.cap() == 0, "invalid custom budget discarded");
    }
    host.select("custom", ctx, "2147483647");
    g.pump_until(ctx_for, [&] { return g[1].room.cap() == 2147483647; }, "custom maximum");
    host.select("format", ctx);
    host.select("weather", ctx);
    host.select("collision", ctx);
    host.select("traffic", ctx);
    host.select("mode", ctx);
    host.select("mode", ctx);
    host.select("budget", ctx);
    check(!g[0].enabled(ctx, "start"), "invalidate prior readiness");
    g.pump_until(ctx_for, [&] {
        for (int i = 0; i < 4; ++i) {
            const auto p = g[i].room.page(ctx);
            if (p.subtitle.find("三局两胜") == std::string::npos || p.body.find("雨天") == std::string::npos ||
                p.body.find("预算 400 元") == std::string::npos || p.body.find("已准备") != std::string::npos)
                return false;
        }
        return true;
    }, "rules");
    auto fun=ctx;
    fun.parts=BikeParts{.tyres="glue"};
    check(!g[0].enabled(fun,"ready"),"entertainment tyres admitted despite host ban");
    host.select("illegal",ctx);
    g.pump_until(ctx_for,[&] {
        return g[2].room.cap()==400 && g[2].room.allows_entertainment() && g[2].enabled(fun,"ready");
    },"entertainment permission must not change the cap");
    fun.parts.gears="long";
    check(!g[2].enabled(fun,"ready"),"entertainment tyres bypassed room budget");
    fun.parts.gears="stock";
    host.select("illegal",ctx);
    g.pump_until(ctx_for,[&] { return !g[2].enabled(fun,"ready"); },"entertainment ban restored");
    check(!host.rival_parts() && !g[1].room.rival_parts(), "old builds invalidated");
    auto wrong_type = ctx;
    wrong_type.vehicle = VehicleId::Trail;
    check(!g[2].enabled(wrong_type, "ready") && g[2].enabled(wrong_type, "vehicle"), "reject wrong vehicle");

    for (int round = 1; round <= 2; ++round) {
        for (int i = 0; i < 4; ++i) g[i].room.select("ready", i == 0 ? owner : ctx);
        g.pump_until(ctx_for, [&] { return g[0].enabled(ctx, "start"); }, "ready");
        const auto race_go = g.env.clock->now() + 5000ms;
        host.select("start", owner);
        g.pump_until(ctx_for, [&] {
            bool all = true;
            for (int i = 0; i < 4; ++i) {
                auto& client = g[i];
                if (auto launch = client.room.take_launch()) {
                    const auto& s = launch->setup;
                    check(launch->countdown_ticks > 0 && launch->countdown_ticks <= 600, "start countdown");
                    check(launch->mode == RideMode::Advanced, "host ride mode");
                    check(s.route.route_code == bedford.route_code && s.traffic == 1 && s.rain &&
                          s.budget == BudgetClass::Cap400 && s.vehicle == VehicleId::Bike, "launch mismatch");
                    client.rider.position = s.route.start_pos;
                    client.rider.speed = 3 + i;
                    client.rider.lean = .1;
                    client.rider.air_pitch = .2;
                    client.rider.stand = .3;
                    client.rider.tuck = .4;
                    client.rider.pedal_phase = -.5 - i;
                    client.rider.has_suspension = true;
                    client.rider.suspension.front.travel = .06;
                    client.rider.suspension.rear.travel = -.07;
                    client.rider.foot_step = .8;
                    client.trial.start_route(s.route, s.budget, "rain", s.parts, launch->countdown_ticks, false, true);
                }
                all = all && client.room.racing() && client.trial.phase() == TrialPhase::Countdown;
            }
            return all;
        }, "synchronized launch");
        g.pump_until(ctx_for, [&] {
            for (int i = 0; i < 4; ++i) {
                const auto& peers = g[i].room.poses();
                if (peers.size() != 3) return false;
                int total = i + 3;
                for (const auto& r : peers) {
                    total += int(r.speed);
                    check(r.seat != i && r.seat >= 0 && r.pose_age_ms >= 0, "peer identity");
                    const auto& m = r.motion;
                    check(m.lean == .1 && m.pitch == .2 && m.stand == .3 && m.tuck == .4 &&
                          m.pedal == -.5 - r.seat && m.front == .06 && m.rear == -.07 && m.foot == .8, "peer motion");
                    check(r.seat <= 1 ? r.skin && r.skin->hash == skin->hash : !r.skin, "peer skin");
                }
                if (total != 18) return false;
            }
            return true;
        }, "pose relay");

        // Reconnect inside 15s grace (including an extended 10s outage via virtual clock!).
        const int seat = g[1].room.seat();
        const auto peer_track=[&]() -> std::uint64_t {
            for (const auto& peer : host.poses()) if (peer.seat==seat) return peer.display_track;
            return 0;
        };
        const auto old_track=peer_track();
        g.env.hub->block_dials = true;
        g[1].room.reconnect();
        g.pump_until(ctx_for, [&] {
            return g[1].room.reconnecting() && host.page(owner).body.find("重连中") != std::string::npos;
        }, "keep lost seat");
        g.advance_by(ctx_for, 10000, 200);
        check(g[1].room.reconnecting() && host.page(owner).body.find("重连中") != std::string::npos,
              "seat survives 10s outage inside 15s grace");
        g.env.hub->block_dials = false;
        g.pump_until(ctx_for, [&] {
            return !g[1].room.reconnecting() && host.poses().size() == 3 && g[1].room.poses().size() == 3;
        }, "restore live race");
        check(g[1].room.seat() == seat && !g[1].room.take_launch() && g[1].room.racing(), "resume without new launch");
        check(old_track && peer_track() && old_track!=peer_track(),"reconnected seat reused old display track");

        g[3].room.retire();
        g.advance_to(ctx_for, race_go + 50ms, 100);
        check(g[1].room.collision(), "collision rule");
        g[1].room.send_contact(2, 7, 0);
        g[1].room.send_contact(2, 0, 0);
        g[1].room.send_contact(2, 3, -4);
        g.pump_until(ctx_for, [&] {
            const auto contacts = g[2].room.take_contacts();
            if (contacts.empty()) return false;
            check(contacts.size() == 1 && contacts.front().first == 1 && contacts.front().second.x == 3 &&
                  contacts.front().second.z == -4, "impulse validation");
            return true;
        }, "guest to guest impulse");
        check(host.take_contacts().empty(), "impulses are private");

        // A finish reached during a brief disconnect must be submitted exactly once.
        g[2].room.reconnect();
        for (int i = 0; i < 3; ++i) g[i].finish(world, 1000 + std::min(i, 1) * 100);
        g.pump_until(ctx_for, [&] {
            for (int i = 0; i < 4; ++i) if (g[i].room.racing()) return false;
            return true;
        }, "settle");
        for (int i = 0; i < 4; ++i) {
            const auto p = g[i].room.page(ctx);
            check(g[i].room.rival_parts() == (i == 0 ? ctx.parts : owner.parts), "fastest opponent build");
            check(p.title == (round == 2 ? "比赛结束" : "本轮成绩"), "clinch");
            check(p.body.find(round == 2 ? "2 胜  8 分" : "1 胜  4 分") != std::string::npos, "leader");
            check(p.body.find("退赛") != std::string::npos, "retired");
            const std::string tied = round == 2 ? "0 胜  6 分" : "0 胜  3 分";
            check(p.body.find(tied) != std::string::npos && p.body.find(tied) != p.body.rfind(tied), "tie ranking");
        }
    }

    host.select("again", ctx);
    g.pump_until(ctx_for, [&] { return g[1].enabled(ctx, "ready"); }, "rematch");
    check(!host.rival_parts() && !g[1].room.rival_parts(), "new match discards last round's build");
    owner.selected = &reverse;
    host.select("route", owner);
    g.pump_until(ctx_for, [&] { return g[2].room.page(ctx).subtitle.ends_with("反向  1 圈"); }, "reverse workshop route");
    g[1].room.leave();
    g.pump_until(ctx_for, [&] { return host.hud().find("3 人") != std::string::npos; }, "leave");
    host.select("ready", owner);
    for (int i : {2, 3}) g[i].room.select("ready", ctx);
    g.pump_until(ctx_for, [&] { return g[0].enabled(owner, "start"); }, "three remaining ready");
    host.select("start", owner);
    g.pump_until(ctx_for, [&] { return g[2].room.racing() && g[3].room.racing(); }, "reverse start");
    for (int i : {0, 2, 3}) {
        auto launch = g[i].room.take_launch();
        check(launch && launch->setup.route.reversed && launch->setup.route.start_heading == reverse.start_heading &&
              launch->setup.route.route_code.find(".reverse.1.") != std::string::npos, "reverse launch mismatch");
    }
    host.leave();
    g.pump_until(ctx_for, [&] { return !g[2].room.active() && !g[3].room.active(); }, "host closes");
}

// Complete the real two-gate Bedford route using continuous fixed steps.
void finish_speed(Client& c,MapWorldQuery& world) {
    auto& trial=c.trial;
    auto& rider=c.rider;
    constexpr double dt=1000./120.;
    while (trial.phase()==TrialPhase::Countdown) trial.step(rider.position,rider,world,dt);
    rider.speed=10;
    for (const auto& gate:trial.active_route().gates) {
        const auto p=gate.pos,f=gate.forward,start=rider.position;
        const Vec3 before{p.x-.05*f.x,p.y+gate.rise,p.z-.05*f.z};
        if (trial.next_gate()>0) {
            const int steps=std::max(1,int(std::ceil(std::hypot(before.x-start.x,before.z-start.z)*12)));
            for (int i=1;i<=steps;++i) {
                const auto prev=rider.position;
                const double t=double(i)/steps;
                rider.position={mix(start.x,before.x,t),mix(start.y,before.y,t),mix(start.z,before.z,t)};
                trial.step(prev,rider,world,dt);
            }
        }
        rider.position={p.x+.05*f.x,p.y+gate.rise,p.z+.05*f.z};
        check(trial.step(before,rider,world,dt).gate_crossed,"speed gate");
    }
    check(trial.phase()==TrialPhase::Finished && trial.speed_result()->verdict==SpeedVerdict::Passed,
          "continuous challenge result");
}

void test_speed_settlement(const BudgetContext& ctx) {
    enum Scenario { Reconnect, Rematch, Buffered, Close };
    for (const auto scenario:{Reconnect,Rematch,Buffered,Close}) {
        RoomGroup<2> g;
        auto& host=g[0].room;
        auto& guest=g[1].room;
        auto context=[&](size_t)->const BudgetContext& { return ctx; };
        auto update=[&](int i){g[i].room.update(ctx,g[i].rider,g[i].trial);};
        host.select("host",ctx);
        host.select("speed",ctx);
        guest.select("join",ctx,host.invite());
        g.pump_until(context,[&]{return g[1].enabled(ctx,"ready");},"speed settlement join");
        host.select("ready",ctx);
        guest.select("ready",ctx);
        g.pump_until(context,[&]{return g[0].enabled(ctx,"start");},"speed settlement ready");
        host.select("start",ctx);
        g.pump_until(context,[&]{return guest.racing();},"speed settlement start");
        const auto round=host.speed_round();
        for (auto& c:g.clients) {
            auto launch=c->room.take_launch();
            check(launch && c->room.speed_round()==round,"round identity");
            const auto& s=launch->setup;
            c->trial.start_route(s.route,s.budget,"day",s.parts,launch->countdown_ticks,false,true);
            c->trial.start_speed_challenge(round);
        }
        g.advance_by(context,30000,100);
        finish_speed(g[1],ctx.world);
        update(1); update(0);
        check(host.page(ctx).body.find("保速达成")!=std::string::npos && !guest.take_speed_result(),
              "host must receive guest report before terminal confirmation");
        if (scenario==Reconnect || scenario==Rematch) {
            guest.reconnect();
            update(1); update(0);
            check(guest.reconnecting(),"guest outage before settlement");
        }
        finish_speed(g[0],ctx.world);
        update(0);
        check(!host.racing() && host.take_speed_result() && !host.take_speed_result(),"host credit once");
        if (scenario==Rematch || scenario==Buffered) {
            host.select("again",ctx);
            update(0);
        } else if (scenario==Close) host.leave();
        if (scenario==Buffered || scenario==Close) {
            update(1); // Race + Done + Lobby (or CLOSE) buffered in a single receive.
            check(scenario==Close?!guest.active():g[1].enabled(ctx,"ready"),"coalesced terminal state");
        } else {
            g.pump_until(context,[&]{return !guest.reconnecting();},"guest grace reconnect");
            check(guest.active() && !guest.racing(),"terminal state after reconnect");
        }
        auto result=guest.take_speed_result();
        check(result && result->attempt==round && result->section==g[1].trial.speed_result()->section &&
            !guest.take_speed_result(),"lost or repeated guest credit");
        ActivityProgress progress;
        check(collect_speed(progress,*result,true) && !collect_speed(progress,*result,true),
              "duplicate activity settlement");
        if (scenario!=Close) {
            guest.reconnect();
            update(1); update(0);
            g.pump_until(context,[&]{return !guest.reconnecting();},"repeat reconnect");
            check(guest.active() && !guest.take_speed_result() && !host.take_speed_result(),
                  "terminal state replay awarded twice");
        }
    }
    std::cout<<"[PASS] speed settlement: grace, rematch, buffered Done + Lobby, close and duplicate delivery\n";
}

void test_speed_invites(const BudgetContext& ctx) {
    RoomGroup<2> g;
    auto& host=g[0].room;
    auto& guest=g[1].room;
    auto ctx_for=[&](size_t)->const BudgetContext& { return ctx; };
    host.select("host",ctx);
    auto reject=[&](const std::string& prefix) {
        const auto invite=host.invite();
        guest.select("join",ctx,prefix+invite.substr(invite.find(' ')));
        g.pump_until(ctx_for,[&]{return !guest.active();},"wrong invitation accepted");
        check(!host.speed_round() && !guest.take_speed_result(),"wrong invitation credited");
    };
    reject("FZ2-C4");
    reject("FZ2-3");
    reject("FZ2-2");
    host.select("speed",ctx);
    check(host.invite().starts_with("FZ2-C4 "),"challenge invitation");
    reject("FZ2-4");
    reject("FZ2-C3");
    reject("FZ2-C2");
    reject("FZ2-C1");
    reject("FZ2-1");
    guest.select("join",ctx,host.invite());
    g.pump_until(ctx_for,[&]{return g[1].enabled(ctx,"ready");},"challenge join");
    const auto current=host.invite();
    host.select("speed",ctx);
    check(!g[0].enabled(ctx,"speed") && host.invite()==current,"rules changed under joined guest");
    guest.reconnect();
    g.tick_all(ctx_for); g.tick_all(ctx_for);
    host.select("speed",ctx);
    check(guest.reconnecting() && host.invite()==current,"rules changed during grace");
    g.pump_until(ctx_for,[&]{return !guest.reconnecting() && g[1].enabled(ctx,"ready");},"speed lobby reconnect");
    for (int round=0;round<2;++round) {
        host.select("ready",ctx);
        guest.select("ready",ctx);
        g.pump_until(ctx_for,[&]{return g[0].enabled(ctx,"start");},"challenge ready");
        host.select("start",ctx);
        g.pump_until(ctx_for,[&]{return guest.racing();},"speed start");
        check(host.speed_round() && host.speed_round()==guest.speed_round(),"shared challenge round");
        for (auto& c:g.clients) {
            auto next=c->room.take_launch();
            check(next.has_value(),"challenge launch");
            auto& s=next->setup;
            c->trial.start_route(s.route,s.budget,"day",s.parts,next->countdown_ticks,false,true);
            c->trial.start_speed_challenge(c->room.speed_round());
        }
        g.advance_by(ctx_for,5300);
        guest.reconnect();
        g.tick_all(ctx_for);g.tick_all(ctx_for);
        g.pump_until(ctx_for,[&]{return !guest.reconnecting() && guest.racing();},"race reconnect");
        host.retire();
        guest.retire();
        g.pump_until(ctx_for,[&]{return !host.racing() && !guest.racing();},"retire challenge");
        check(!guest.take_speed_result() && !host.take_speed_result(),"retired result credited");
        if (!round) {
            host.select("again",ctx);
            g.pump_until(ctx_for,[&]{return g[1].enabled(ctx,"ready");},"challenge rematch");
        }
    }
    host.leave();
}

void test_reconnect_grace_expiry(const BudgetContext& ctx) {
    RoomGroup<2> g;
    auto& host = g[0].room;
    auto& guest = g[1].room;
    auto ctx_for = [&](size_t) -> const BudgetContext& { return ctx; };

    host.select("host", ctx);
    guest.select("join", ctx, host.invite());
    g.pump_until(ctx_for, [&] { return g[1].enabled(ctx, "ready"); }, "expiry lobby join");

    // 1. Silent traffic blackhole triggers the 15s idle link timeout, then recovers inside grace.
    g.env.hub->drop_traffic = true;
    g.env.hub->block_dials = true;
    g.advance_by(ctx_for, 15400, 200);
    check(guest.reconnecting() && host.page(ctx).body.find("重连中") != std::string::npos,
          "15s idle link timeout enters reconnect grace");
    g.env.hub->drop_traffic = false;
    g.env.hub->block_dials = false;
    g.pump_until(ctx_for, [&] { return !guest.reconnecting() && g[1].enabled(ctx, "ready"); },
                 "recover after idle link timeout");

    // 2. Hard outage exceeding 15s grace expires guest retry and frees host seat cleanly.
    g.env.hub->block_dials = true;
    guest.reconnect();
    g.tick_all(ctx_for);
    g.tick_all(ctx_for);
    const auto outage_start = g.env.clock->now();
    check(guest.reconnecting() && host.page(ctx).body.find("重连中") != std::string::npos, "grace started");

    g.advance_to(ctx_for, outage_start + 14900ms, 200);
    check(guest.reconnecting() && host.page(ctx).body.find("重连中") != std::string::npos,
          "grace still active at 14.9s");

    g.advance_to(ctx_for, outage_start + 15100ms, 50);
    check(!guest.active() && guest.page(ctx).body.find("重连超时") != std::string::npos,
          "guest expired after 15s grace");
    check(host.hud().find("1 人") != std::string::npos, "host released seat after 15s grace");

    g.env.hub->block_dials = false;
    host.leave();
}

void test_tuning_deadline_and_blind(const BudgetContext& ctx) {
    // 1. Custom 0-0 random budget.
    {
        RoomGroup<2> g;
        auto& host = g[0].room;
        auto& guest = g[1].room;
        auto ctx_for = [&](size_t) -> const BudgetContext& { return ctx; };
        host.select("host", ctx);
        guest.select("join", ctx, host.invite());
        g.pump_until(ctx_for, [&] { return g[1].enabled(ctx, "ready"); }, "custom lobby");
        host.select("custom", ctx, "0-0");
        g.pump_until(ctx_for, [&] { return guest.page(ctx).body.find("随机 ¥0 至 0") != std::string::npos; },
                     "custom random budget");
        host.select("ready", ctx);
        guest.select("ready", ctx);
        g.pump_until(ctx_for, [&] { return g[0].enabled(ctx, "start"); }, "custom ready");
        host.select("start", ctx);
        g.pump_until(ctx_for, [&] { return guest.cap() == 0 && host.cap() == 0; }, "zero random amount");
        guest.select("ready", ctx);
        host.select("ready", ctx);
        g.pump_until(ctx_for, [&] { return host.racing() && guest.racing(); }, "custom start");
        for (int i : {0, 1}) {
            auto next = g[i].room.take_launch();
            check(next.has_value(), "custom launch");
            g[i].trial.start_route(next->setup.route, next->setup.budget, "day", next->setup.parts,
                                   next->countdown_ticks, false, true);
        }
        host.retire();
        guest.retire();
        g.pump_until(ctx_for, [&] { return !host.racing() && !guest.racing(); }, "custom settle");
        host.leave();
        g.pump_until(ctx_for, [&] { return !guest.active(); }, "close custom");
    }

    // 2. 30s timed tuning deadline fallback to stock for unready/over-budget/illegal builds.
    {
        RoomGroup<4> g;
        auto c0 = ctx, c1 = ctx, c2 = ctx, c3 = ctx;
        c0.parts.tyres = "race";
        c1.parts.tyres = "race";
        c2.parts.tyres = "race";
        c2.parts.gears = "short";
        c3.parts.tyres = "race";
        c3.parts.sprint = "rocket";
        auto ctx_for = [&](size_t i) -> const BudgetContext& {
            return i == 0 ? c0 : i == 1 ? c1 : i == 2 ? c2 : c3;
        };

        auto& host = g[0].room;
        host.select("host", c0);
        host.select("custom", c0, "300-300"); // Fixed ¥300 random budget with 30s tuning window.
        for (int i = 1; i < 4; ++i) {
            g[i].room.select("join", ctx_for(i), host.invite());
            g.pump_until(ctx_for, [&] { return g[i].enabled(ctx_for(i), "ready"); }, "tuning join");
        }
        for (int i = 0; i < 4; ++i) g[i].room.select("ready", ctx_for(i));
        g.pump_until(ctx_for, [&] { return g[0].enabled(c0, "start"); }, "tuning lobby startable");

        const auto deadline = g.env.clock->now() + 30000ms;
        host.select("start", c0);
        g.pump_until(ctx_for, [&] {
            return host.cap() == 300 && g[1].room.cap() == 300 &&
                   g[2].room.page(c2).title.starts_with("限时改车");
        }, "enter 30s tuning");

        // Seat 0 confirms valid build; seat 1 stays unready; seats 2 (over-budget) & 3 (illegal) are blocked.
        check(g[0].enabled(c0, "ready") && g[1].enabled(c1, "ready") &&
              !g[2].enabled(c2, "ready") && !g[3].enabled(c3, "ready"), "reject over-budget and illegal in tuning");
        host.select("ready", c0);

        g.advance_to(ctx_for, deadline - 100ms, 200);
        check(!host.racing() && host.page(c0).title.starts_with("限时改车"), "still tuning before deadline");

        g.advance_to(ctx_for, deadline + 20ms, 20);
        g.pump_until(ctx_for, [&] {
            return host.racing() && g[1].room.racing() && g[2].room.racing() && g[3].room.racing();
        }, "deadline auto-launch");

        auto l0 = host.take_launch();
        check(l0 && l0->setup.parts.tyres == "race" && host.hud().find("原厂车") == std::string::npos,
              "confirmed tuning kept parts");
        for (int i = 1; i < 4; ++i) {
            auto li = g[i].room.take_launch();
            check(li && li->setup.parts == BikeParts{} && g[i].room.hud().find("原厂车") != std::string::npos,
                  "deadline fallback to stock");
        }
        host.leave();
    }

    // 3. Blind 3-round random budget.
    {
        RoomGroup<2> g;
        auto& host = g[0].room;
        auto& guest = g[1].room;
        auto ctx_for = [&](size_t) -> const BudgetContext& { return ctx; };
        host.select("host", ctx);
        for (int i = 0; i < 3; ++i) host.select("format", ctx); // Blind
        guest.select("join", ctx, host.invite());
        g.pump_until(ctx_for, [&] { return g[1].enabled(ctx, "ready"); }, "blind join");
        host.select("random", ctx);
        g.pump_until(ctx_for, [&] { return guest.page(ctx).body.find("随机") != std::string::npos; }, "random budget");

        for (int round = 0; round < 3; ++round) {
            host.select("ready", ctx);
            guest.select("ready", ctx);
            g.pump_until(ctx_for, [&] { return g[0].enabled(ctx, "start"); }, "blind ready");
            host.select("start", ctx);
            g.pump_until(ctx_for, [&] { return guest.page(ctx).title.starts_with("限时改车"); }, "timed tuning");
            check(host.cap() >= 300 && host.cap() <= 700 && guest.cap() == host.cap(), "same budget");
            auto costly = ctx;
            costly.parts = {"race", "long", "power", "aero", "burst"};
            check(!g[1].enabled(costly, "ready"), "budget gate");
            guest.select("ready", ctx);
            host.select("ready", ctx);
            g.pump_until(ctx_for, [&] { return host.racing() && guest.racing(); }, "blind start");
            for (int i : {0, 1}) {
                auto next = g[i].room.take_launch();
                check(next.has_value(), "blind launch");
                g[i].trial.start_route(next->setup.route, next->setup.budget, "day", next->setup.parts,
                                       next->countdown_ticks, false, true);
            }
            check(g[0].trial.active_route().route_code == g[1].trial.active_route().route_code &&
                  g[0].trial.active_route().official, "blind draws shared local official course");
            host.retire();
            guest.retire();
            g.pump_until(ctx_for, [&] { return !host.racing() && !guest.racing(); }, "blind settle");
            check(guest.page(ctx).title == (round == 2 ? "比赛结束" : "本轮成绩"), "blind three rounds");
        }
        host.leave();
        g.pump_until(ctx_for, [&] { return !guest.active(); }, "close blind");
    }
}

void test_district_catalog_and_duel(const BudgetContext& bloomsbury_ctx) {
    // 1. Verify all 6 district maps' revision, course, trigger -> clue -> exit order through FriendsRoom.
    Vec3 bloomsbury_exit{};
    for (const char* map_id : {"shunde2", "gdut", "zzu", "whut", "yuehai", "bloomsbury"}) {
        const std::string root = std::string("assets/maps/") + map_id + "/";
        MapWorldQuery city(root + "world.fzwq");
        const auto courses = load_official_courses(city, root + "official.json");
        BudgetContext ctx{city, courses, &courses.front().route, VehicleId::Bike, {}, false, 0};

        RoomGroup<3> g;
        auto& host = g[0].room;
        auto& guest = g[1].room;
        auto ctx_for = [&](size_t) -> const BudgetContext& { return ctx; };

        host.select("host", ctx);
        for (int i = 0; i < 5; ++i) host.select("format", ctx); // District
        check(host.district(), std::string("district catalog accepted ") + map_id);
        guest.select("join", ctx, host.invite());
        g.pump_until(ctx_for, [&] { return g[1].enabled(ctx, "ready"); }, std::string("district join ") + map_id);

        if (std::string(map_id) == "bloomsbury") {
            g[2].room.select("join", ctx, host.invite());
            g.pump_until(ctx_for, [&] { return !g[2].room.active(); }, "district third rider rejected");
            check(g[2].room.page(ctx).body.find("两人") != std::string::npos, "duel capacity");
        }

        auto launch_leg = [&]() -> FriendsTime {
            host.select("ready", ctx);
            guest.select("ready", ctx);
            g.pump_until(ctx_for, [&] { return g[0].enabled(ctx, "start"); }, "district ready");
            const auto race_go = g.env.clock->now() + 5000ms;
            host.select("start", ctx);
            g.pump_until(ctx_for, [&] { return host.racing() && guest.racing(); }, "district start");
            for (int i : {0, 1}) {
                auto next = g[i].room.take_launch();
                check(next.has_value(), "district launch");
                g[i].rider.position = next->setup.route.start_pos;
                g[i].rider.speed = 0;
                g[i].trial.start_route(next->setup.route, next->setup.budget, "day", next->setup.parts,
                                       next->countdown_ticks, false, true);
            }
            return race_go;
        };

        const auto race_go = launch_leg();
        check(host.chasing() && host.district() && host.locked() && !guest.locked() &&
              !host.collision() && host.cap() < 0, "district rules");

        // Runner pulls away from the shared start during the 4s head start so unlocking at 4000ms doesn't instant-tag.
        g[1].rider.position.x += 10.0;

        // Advance to t = +3999ms: hunter still locked, runner sees 2 trigger zones, replay captures runner.
        g.advance_to(ctx_for, race_go + 3999ms, 100);
        check(host.locked() && host.poses().empty() && host.replay_poses().size() == 1 &&
              guest.radar().size() == 2 && guest.hud().find("经过") != std::string::npos,
              "district 4s lead lock and trigger radar");

        g.advance_to(ctx_for, race_go + 4000ms, 1);
        check(!host.locked(), "hunter unlocked at 4000ms");

        // Runner enters trigger zone -> hunter gets 3s clue, runner radar switches to 2 exit zones.
        const Vec3 trigger = guest.radar().front();
        g[1].rider.position = {trigger.x, 0, trigger.z};
        g.pump_until(ctx_for, [&] {
            return host.radar().size() == 1 && guest.hud().find("撤离") != std::string::npos &&
                   guest.radar().size() == 2;
        }, std::string("district trigger ") + map_id);

        const Vec3 exit_zone = guest.radar().back();
        if (std::string(map_id) == "bloomsbury") {
            bloomsbury_exit = exit_zone;
            // Clue expires after 3000ms.
            g.advance_by(ctx_for, 3100, 100);
            check(host.radar().empty(), "district clue expired after 3s");
        }

        g[1].rider.position = {exit_zone.x, 0, exit_zone.z};
        g.pump_until(ctx_for, [&] { return !host.racing() && !guest.racing(); },
                     std::string("district escape ") + map_id);
        check(guest.chase_result().caption.find("撤离") != std::string::npos &&
              host.page(ctx).body.find("1 胜  1 分") != std::string::npos, "district escape score");

        if (std::string(map_id) == "bloomsbury") {
            // Round 2: roles swap, hunter retires -> split 1-1 tie.
            launch_leg();
            check(guest.locked() && !host.locked(), "duel role swap");
            guest.retire();
            g.pump_until(ctx_for, [&] { return !host.racing() && !guest.racing(); }, "district retirement");
            check(guest.page(ctx).title == "比赛结束" &&
                  guest.page(ctx).body.find("冠军") != guest.page(ctx).body.rfind("冠军"), "duel tie");
        }
        host.leave();
        g.pump_until(ctx_for, [&] { return !guest.active(); }, "close district");
    }

    // 2. Exit before trigger ignored + exact 85s district timeout (84999ms racing -> 85000ms hunter wins).
    {
        RoomGroup<2> g;
        auto& host = g[0].room;
        auto& guest = g[1].room;
        auto ctx_for = [&](size_t) -> const BudgetContext& { return bloomsbury_ctx; };
        host.select("host", bloomsbury_ctx);
        for (int i = 0; i < 5; ++i) host.select("format", bloomsbury_ctx);
        guest.select("join", bloomsbury_ctx, host.invite());
        g.pump_until(ctx_for, [&] { return g[1].enabled(bloomsbury_ctx, "ready"); }, "timeout duel join");
        host.select("ready", bloomsbury_ctx);
        guest.select("ready", bloomsbury_ctx);
        g.pump_until(ctx_for, [&] { return g[0].enabled(bloomsbury_ctx, "start"); }, "timeout duel ready");
        const auto race_go = g.env.clock->now() + 5000ms;
        host.select("start", bloomsbury_ctx);
        g.pump_until(ctx_for, [&] { return host.racing() && guest.racing(); }, "timeout duel start");
        for (int i : {0, 1}) {
            auto next = g[i].room.take_launch();
            check(next.has_value(), "timeout duel launch");
            g[i].rider.position = next->setup.route.start_pos;
            g[i].trial.start_route(next->setup.route, next->setup.budget, "day", next->setup.parts,
                                   next->countdown_ticks, false, true);
        }

        // Standing directly in an exit zone without triggering first must NOT settle the leg.
        g[1].rider.position = {bloomsbury_exit.x, 0, bloomsbury_exit.z};
        g.advance_to(ctx_for, race_go + 2000ms, 100);
        check(host.racing() && guest.hud().find("经过") != std::string::npos, "exit requires trigger");

        g.advance_to(ctx_for, race_go + 84999ms, 200);
        check(host.racing() && guest.racing(), "still racing at 84999ms");

        g.advance_to(ctx_for, race_go + 85000ms, 1);
        g.pump_until(ctx_for, [&] { return !host.racing() && !guest.racing(); }, "district timeout settle");
        check(host.chase_result().caption.find("守住出口") != std::string::npos, "hunter wins on 85s timeout");
        host.leave();
    }
}

void test_chase_mechanics_and_scoring(const BudgetContext& ctx) {
    RoomGroup<4> g;
    auto& host = g[0].room;
    auto ctx_for = [&](size_t) -> const BudgetContext& { return ctx; };

    host.select("host", ctx);
    for (int i = 0; i < 4; ++i) host.select("format", ctx); // Chase
    for (int i = 1; i < 4; ++i) {
        g[i].room.select("join", ctx, host.invite());
        g.pump_until(ctx_for, [&] { return g[i].enabled(ctx, "ready"); }, "chase join");
    }

    auto launch_round = [&]() -> FriendsTime {
        for (int i = 0; i < 4; ++i) g[i].room.select("ready", ctx);
        g.pump_until(ctx_for, [&] { return g[0].enabled(ctx, "start"); }, "chase ready");
        const auto race_go = g.env.clock->now() + 5000ms;
        host.select("start", ctx);
        g.pump_until(ctx_for, [&] {
            return host.racing() && g[1].room.racing() && g[2].room.racing() && g[3].room.racing();
        }, "chase start");
        for (int i = 0; i < 4; ++i) {
            auto next = g[i].room.take_launch();
            check(next.has_value(), "chase launch");
            g[i].rider.position = next->setup.route.start_pos;
            g[i].rider.speed = 0;
            g[i].trial.start_route(next->setup.route, next->setup.budget, "day", next->setup.parts,
                                   next->countdown_ticks, false, true);
        }
        return race_go;
    };

    // Round 1: seat 0 is hunter. Test 6s lead, height separation, cloak & cooldown, ChaseLock (hold/gap/instant), 120s deadline & scoring.
    const auto go1 = launch_round();
    check(host.chasing() && host.locked() && !g[1].room.locked(), "hunter 6s lead lock");
    const Vec3 origin = g[0].rider.position;
    const Vec3 fwd = g[0].trial.active_route().gates.front().forward;
    auto offset = [&](double along, double dy = 0.) -> Vec3 {
        return {origin.x + fwd.x * along, origin.y + dy, origin.z + fwd.z * along};
    };

    // Keep all runners away from hunter initially; seat 3 stays far for radar/cloak & survival.
    g[1].rider.position = offset(0., 2.0); // Same x/z, +2m vertical separation.
    g[2].rider.position = {origin.x + 110, origin.y, origin.z};
    g[3].rider.position = {origin.x + 110, origin.y, origin.z};

    g.advance_to(ctx_for, go1 + 4200ms, 100);
    check(host.locked() && !host.radar().empty() && g[3].enabled(ctx, "cloak"), "far radar ping & cloak available");

    // Seat 3 activates cloak (4.5s active, 22s cooldown); hides far radar ping.
    g[3].room.select("cloak", ctx);
    g.pump_until(ctx_for, [&] { return g[3].room.hud().find("静默中") != std::string::npos; }, "cloak active");
    g[2].rider.position = offset(20.); // Move seat 2 within 55m so only seat 3 is far.
    g.advance_to(ctx_for, go1 + 5999ms, 100);
    check(host.locked(), "hunter still locked at 5999ms");

    g.advance_to(ctx_for, go1 + 6000ms, 1);
    check(!host.locked(), "hunter unlocked at 6000ms");

    // Height separation (> 1.6m) prevents catch even directly overhead.
    g.advance_by(ctx_for, 1000, 50);
    check(host.page(ctx).body.find("被抓") == std::string::npos, "height separation prevents catch");

    // Near visibility: even if seat 2 cloaks near hunter, hunter still sees seat 2.
    g[2].room.select("cloak", ctx);
    g.pump_until(ctx_for, [&] { return g[2].room.hud().find("静默中") != std::string::npos; }, "seat 2 cloak");
    check(!host.poses().empty() && !host.radar().empty(), "cloak does not hide nearby rider");

    // Seat 3's cloak must enter cooldown after 4.5s and be ready again after 22s.
    g.advance_to(ctx_for, go1 + 9200ms, 100);
    check(g[3].room.hud().find("冷却") != std::string::npos && !g[3].enabled(ctx, "cloak"), "cloak cooldown");

    // ChaseLock: hold seat 1 at 1.5m (between 0.85m instant and 3.5m reach) for 300ms -> not caught.
    g[1].rider.position = offset(10.);
    g.advance_by(ctx_for, 300, 50);
    g[1].rider.position = offset(1.5);
    g.advance_by(ctx_for, 300, 50);
    check(host.page(ctx).body.find("被抓") == std::string::npos, "chase lock requires 650ms hold");

    // Break sight/distance for >450ms -> lock resets!
    g[1].rider.position = offset(10.);
    g.advance_by(ctx_for, 600, 50);
    g[1].rider.position = offset(1.5);
    g.advance_by(ctx_for, 300, 50);
    check(host.page(ctx).body.find("被抓") == std::string::npos, "chase lock reset after >450ms gap");

    // Keep holding >= 650ms -> caught (< 60s, so 0 points for seat 1).
    g.pump_until(ctx_for, [&] { return host.page(ctx).body.find("被抓") != std::string::npos; },
                 "continuous 650ms chase lock catches runner", 60, 50);
    g[1].rider.position = offset(30.);

    // Advance past 60s survival bonus threshold, then instant-catch seat 2 at 0.8m (<= 0.85m).
    g.advance_to(ctx_for, go1 + 60100ms, 200);
    check(g[3].enabled(ctx, "cloak"), "cloak ready after 22s cooldown");
    g[2].rider.position = offset(0.8);
    g.pump_until(ctx_for, [&] { return g[2].room.hud().find("已被抓获") != std::string::npos; },
                 "instant catch at <=0.85m after 60s", 40, 50);

    // Seat 3 survives to exact 120s deadline: still racing at 119999ms, settles at 120000ms.
    g.advance_to(ctx_for, go1 + 119999ms, 200);
    check(host.racing() && g[3].room.racing(), "still racing at 119999ms");
    g.advance_to(ctx_for, go1 + 120000ms, 1);
    g.pump_until(ctx_for, [&] { return !host.racing() && !g[3].room.racing(); }, "120s survival settle");
    const auto r1_body = host.page(ctx).body;
    check(r1_body.find("0 胜  4 分") != std::string::npos &&
          r1_body.find("1 胜  3 分") != std::string::npos &&
          r1_body.find("0 胜  1 分") != std::string::npos &&
          r1_body.find("0 胜  0 分") != std::string::npos, "chase round 1 points and survival bonus");

    // Round 2: hunter rotates to seat 1; hunter retires -> all runners survive.
    launch_round();
    check(!host.locked() && g[1].room.locked(), "round 2 hunter rotation");
    g[1].room.retire();
    g.pump_until(ctx_for, [&] { return !host.racing() && !g[1].room.racing(); }, "hunter retirement settle");
    check(host.page(ctx).body.find("2 胜  6 分") != std::string::npos, "seat 3 second survival win");

    // Round 3: hunter rotates to seat 2; seat 3 retires, seats 0 and 1 caught -> sweep bonus & match done!
    const auto go3 = launch_round();
    check(!host.locked() && !g[1].room.locked() && g[2].room.locked(), "round 3 hunter rotation");
    g[3].room.retire();
    g[0].rider.position = offset(0.5);
    g[1].rider.position = offset(0.5);
    g[2].rider.position = offset(0.0);
    g.advance_to(ctx_for, go3 + 6100ms, 100);
    g.pump_until(ctx_for, [&] { return !host.racing() && !g[2].room.racing(); }, "chase round 3 sweep", 60, 50);
    check(host.page(ctx).title == "比赛结束" &&
          g[2].room.page(ctx).body.find("全部抓获") != std::string::npos &&
          g[2].room.page(ctx).body.find("2 胜  9 分") != std::string::npos, "chase sweep bonus and final standings");

    host.leave();
    g.pump_until(ctx_for, [&] { return !g[1].room.active(); }, "close chase");
}

// Lean end-to-end smoke test through the default production Winsock2/POSIX TCP + steady_clock adapter.
void test_real_tcp_loopback_smoke(const BudgetContext& ctx, const SkinPtr& skin) {
    using Clock = std::chrono::steady_clock;
    Client host;
    Client guest;
    guest.room.set_skin(skin);

    auto spin = [&](auto pred, const std::string& why, int timeout_ms = 2500) {
        const auto until = Clock::now() + std::chrono::milliseconds(timeout_ms);
        do {
            host.room.update(ctx, host.rider, host.trial);
            guest.room.update(ctx, guest.rider, guest.trial);
            if (pred()) return;
            std::this_thread::sleep_for(2ms);
        } while (Clock::now() < until);
        throw std::runtime_error("real TCP smoke: " + why);
    };

    host.room.select("host", ctx);
    const auto invite = host.room.invite();
    check(invite.starts_with("FZ2-4 127.0.0.1:"), "real TCP default listener loopback");
    guest.room.select("join", ctx, invite);
    spin([&] { return guest.enabled(ctx, "ready"); }, "join over TCP");

    host.room.select("ready", ctx);
    guest.room.select("ready", ctx);
    spin([&] { return host.enabled(ctx, "start"); }, "ready over TCP");

    host.room.select("start", ctx);
    spin([&] { return host.room.racing() && guest.room.racing(); }, "launch over TCP");

    for (Client* c : {&host, &guest}) {
        auto launch = c->room.take_launch();
        check(launch.has_value(), "TCP launch payload");
        c->rider.position = launch->setup.route.start_pos;
        c->rider.speed = 4.0;
        c->trial.start_route(launch->setup.route, launch->setup.budget, "day", launch->setup.parts,
                             launch->countdown_ticks, false, true);
    }

    spin([&] {
        return host.room.poses().size() == 1 && host.room.poses().front().skin &&
               host.room.poses().front().skin->hash == skin->hash && guest.room.poses().size() == 1;
    }, "live pose and skin relay over TCP");

    guest.room.leave();
    spin([&] { return !guest.room.active() && !guest.room.needs_update() && host.room.hud().find("1 人") != std::string::npos; },
         "clean TCP leave drain");
    host.room.leave();
    spin([&] { return !host.room.active() && !host.room.needs_update(); }, "clean TCP host close");
}

void test_room_maps(const std::filesystem::path& fixtures,const std::filesystem::path& stress) {
    namespace fs=std::filesystem;
    const auto root=fixtures/"rooms";
    check(fs::create_directory(root),"fresh map transfer test directory");
    MapLibrary author(root/"host"),visitor(root/"guest"),conflict(root/"conflict"),empty(root/"empty");
    auto install=[&](MapLibrary& lib,const std::string& name) {
        auto entry=lib.prepare(fixtures/(name+".json"));
        check(lib.install(entry),"map installation");
        return entry;
    };
    auto base=install(author,"deck"),next=install(author,"next"),large=install(author,"long");
    auto other=install(conflict,"conflict");
    auto existing=install(visitor,"deck");
    MapWorldQuery w(base->desc.world_path),v(next->desc.world_path),u(large->desc.world_path);
    MapWorldQuery city("assets/maps/whut/world.fzwq");
    auto local=load_official_courses(city,"assets/maps/whut/official.json");
    const BudgetContext start{city,local,&local.front().route,VehicleId::Bike,{},false,0};
    const BudgetContext a{w,base->courses,&base->courses.front().route,VehicleId::Bike,{},false,0};
    const BudgetContext b{v,next->courses,&next->courses.front().route,VehicleId::Bike,{},false,0};
    const BudgetContext c{u,large->courses,&large->courses.front().route,VehicleId::Bike,{},false,0};
    check(w.campus()==v.campus() && w.map_revision()!=v.map_revision(),"revision fixture");
    check(base->hash!=other->hash && base->hash.size()==64,"different content hash");
    auto rejected=[&](const std::string& frame,bool stall=false) {
        VirtualEnv env;
        auto transport=env.hub->make_transport();
        std::uint16_t port=0;
        auto server=transport->listen("127.0.0.1",0,port);
        Client client(env.hub->make_transport(),env.clock);
        auto& room=client.room;
        room.bind_maps(visitor);
        room.select("join",a,"FZ2-4 127.0.0.1:"+std::to_string(port)+"#ABCDEFGH");
        auto socket=server->accept();
        check(room.active() && socket,"test room connection");
        send_all(*socket,"TICKET 1 "+std::string(32,'A')+"\n"+frame+"\n");
        if(stall) {
            room.update(a,client.rider,client.trial);
            check(room.page(a).body.find("正在接收地图")!=std::string::npos,"map download did not begin");
            for(int i=0;i<8 && room.active();++i) {
                send_all(*socket,"PING\n");
                env.clock->advance_ms(2000);
                room.update(a,client.rider,client.trial);
            }
            check(room.page(a).body.find("传输超时")!=std::string::npos,"heartbeat cannot hide stalled transfer");
        }
        for(int i=0;i<5000 && room.active();++i) {
            room.update(a,client.rider,client.trial);
            check(room.begin_map_load().empty(),"invalid transfer accepted");
            if(room.active()) std::this_thread::sleep_for(1ms);
        }
        check(!room.active() && visitor.maps().size()==1,"invalid room data not rejected");
        if(frame.starts_with("PACK ")) check(room.page(a).body.find("协议不一致")!=std::string::npos,
                                              "legacy map protocol reported");
    };
    const auto prefix="PACK2 "+v.campus()+" "+v.map_revision()+" ";
    auto packet=[&](const std::string& hash,const std::string& body) {
        return prefix+hash+" "+std::to_string(body.size())+"\nPART2 0 "+body;
    };
    rejected("PACK "+v.campus()+" "+v.map_revision()+" "+next->hash+" "+next->canonical);
    rejected(packet(base->hash,next->canonical));
    rejected(packet(base->hash,base->canonical));
    rejected(packet(next->hash,"{"));
    rejected(packet(next->hash,next->canonical+" "));
    rejected("PART2 0 {}");
    rejected(prefix+next->hash+" 0");
    rejected(prefix+next->hash+" "+std::to_string(map_limits::transfer_bytes+1));
    rejected(prefix+next->hash+" 3\nPART2 0 {}");
    rejected(prefix+next->hash+" 2\nPART2 1 {}");
    rejected(prefix+next->hash+" 2\n"+prefix+next->hash+" 2");
    rejected(prefix+next->hash+" 2",true);
    rejected("MAP "+w.campus()+" "+w.map_revision());
    // Test both gates independently. The previous driving protocol cannot
    // take a seat. A current peer must also advertise chunked map support.
    for (bool old_rules : {true,false}) {
        VirtualEnv env;
        auto host=env.make_client();
        host->room.bind_maps(author);
        host->room.select("host",a);
        std::string code;
        const auto [ip,port]=parse_invite_addr(host->room.invite(),code);
        auto socket=env.hub->make_transport()->dial(ip,port);
        send_all(*socket,(old_rules?"HELLO6 ":"HELLO7 ")+code+" whut 1 -\nPING\n");
        host->room.update(a,host->rider,host->trial);
        char buffer[1024];
        size_t received=0;
        socket->recv_bytes(buffer,sizeof(buffer),received);
        auto response=std::string_view(buffer,received);
        check(response.find("RULES\n")!=response.npos && response.find("PACK2 ")==response.npos,
              "incompatible guest rejected before sharing");
        const bool ticket=response.find("TICKET ")!=response.npos;
        if (old_rules) check(!ticket,"old riding rules received a seat");
        else check(ticket && host->room.page(a).body.find("协议不一致")!=std::string::npos,
                   "missing map capability after current handshake");
    }
    {
        RoomGroup<2> g;
        auto& h=g[0].room;
        auto& guest=g[1].room;
        h.bind_maps(author);
        guest.bind_maps(conflict);
        h.select("host",a);
        guest.select("join",a,h.invite());
        check(guest.active(),"join for conflict");
        g.pump_until([&](size_t)->const auto&{return a;},[&]{return !guest.active();},"same revision conflict");
        check(guest.page(a).body.find("同修订")!=std::string::npos && conflict.maps().front()==other,
              "preserve different local content");
    }
    {
        // Both peers begin with an index-only copy. Selecting an unvisited
        // map must not run conversion on the UI or heartbeat thread.
        MapLibrary host_index(root/"host"),guest_index(root/"guest");
        host_index.load(true);
        guest_index.load(true);
        RoomGroup<2> pair;
        auto& owner=pair[0].room;
        auto& receiver=pair[1].room;
        owner.bind_maps(host_index);
        receiver.bind_maps(guest_index);
        owner.select("host",start);
        receiver.select("join",start,owner.invite());
        pair.pump_until([&](size_t)->const auto&{return start;},[&]{return pair[1].enabled(start,"ready");},"indexed room");
        owner.show_maps({{base->desc.id,base->desc.title}});
        owner.select("map:"+base->desc.id,start);
        check(owner.begin_map_load().empty() && owner.page(start).body.find("正在校验")!=std::string::npos,
              "host defers cold conversion");
        for(int i=0;i<2;++i) {
            auto& room=pair[i].room;
            const auto deadline=std::chrono::steady_clock::now()+10s;
            while(room.active() && !room.pending_map() && std::chrono::steady_clock::now()<deadline) {
                pair.tick_all([&](size_t seat)->const auto&{return seat<size_t(i)?a:start;});
                std::this_thread::sleep_for(1ms);
            }
            auto map=room.pending_map();
            check(map && !map->temporary && map->canonical==base->canonical &&
                  room.begin_map_load()==base->desc.id,"async library handoff");
            room.map_loaded(a);
        }
        pair.pump_until([&](size_t)->const auto&{return a;},[&]{return pair[1].enabled(a,"ready");},"indexed guest ready");
    }
    RoomGroup<3> g;
    g.env.hub->max_chunk=97;
    auto& h=g[0].room;
    auto& guest=g[1].room;
    auto& late=g[2].room;
    h.bind_maps(author);
    guest.bind_maps(visitor);
    late.bind_maps(empty);
    h.select("host",a);
    guest.select("join",a,h.invite());
    g.pump_until([&](size_t)->const auto&{return a;},[&]{return g[1].enabled(a,"ready");},"reuse identical map");
    check(!guest.loading_map() && !guest.pending_map(),"no duplicate geometry on matching map");
    auto switch_to=[&](const BudgetContext& from,const BudgetContext& to,LocalEntry map) {
        h.show_maps({{map->desc.id,map->desc.title}});
        h.select("map:"+map->desc.id,from);
        check(h.begin_map_load()==map->desc.id && h.accept_map(to.world) && !h.accept_map(from.world),"switch revision");
        h.map_loaded(to);
    };
    auto wait_for=[&](const BudgetContext& from,const BudgetContext& to,LocalEntry map,bool joining) {
        bool loaded[3]={true,false,!joining};
        const auto timeout=std::chrono::steady_clock::now()+8s;
        while(std::chrono::steady_clock::now()<timeout) {
            g.tick_all([&](size_t i)->const auto&{return loaded[i]?to:i==2?start:from;});
            for(int i=1;i<=(joining?2:1);++i) if(!loaded[i]) {
                auto& room=g[i].room;
                auto key=room.begin_map_load();
                if(key.empty()) continue;
                auto temp=room.pending_map();
                check(key==map->desc.id && temp && temp->temporary && temp->canonical==map->canonical &&
                      temp->hash==map->hash && room.accept_map(to.world),"guest validated package");
                bool refused=false;
                try { visitor.install(temp); } catch(const std::exception&) {refused=true;}
                check(refused && !g[0].enabled(to,"start") && h.page(to).body.find("正在加载地图")!=std::string::npos,
                      "host sees pending guest, no installation or premature launch");
                room.map_loaded(to);
                loaded[i]=true;
            }
            if(loaded[1] && loaded[2] && g[1].enabled(to,"ready") && (!joining || g[2].enabled(to,"ready"))) return;
            std::this_thread::sleep_for(1ms);
        }
        throw std::runtime_error("room map switch timed out: "+guest.page(from).body+" / "+late.page(start).body);
    };
    switch_to(a,b,next);
    wait_for(a,b,next,false);
    switch_to(b,c,large);
    late.select("join",start,h.invite());
    check(late.active(),"late guest from a built-in map");
    wait_for(b,c,large,true);
    check(visitor.maps().size()==1 && visitor.maps()[0]==existing && empty.maps().empty() &&
          !fs::exists(root/"empty/maps.json"),"no visitor installation");
    h.leave();
    g.pump_until([&](size_t)->const auto&{return c;},[&]{return !guest.active() && !late.active();},"room shutdown");
    if(!stress.empty()) {
        auto big=author.prepare(stress);
        check(big->canonical.size()>240000 && !big->courses.empty() && author.install(big),"large course fixture");
        MapWorldQuery scene(big->desc.world_path);
        const BudgetContext d{scene,big->courses,&big->courses.front().route,VehicleId::Bike,{},false,0};
        auto ctx=[&](size_t i)->const auto&{return i?start:d;};
        {
            RoomGroup<2> drop;
            auto& host=drop[0].room;
            host.bind_maps(author);
            host.select("host",d);
            drop[1].room.bind_maps(empty);
            drop[1].room.select("join",start,host.invite());
            drop.pump_until(ctx,[&]{return drop[1].room.page(start).body.find("正在接收地图")!=std::string::npos;},
                            "download started");
            drop.clients[1]=drop.env.make_client(); // lose the socket without LEAVE
            drop.pump_until(ctx,[&]{return host.hud().find("1 人")!=std::string::npos;},"lost transfer releases seat",10);
            drop[1].room.bind_maps(empty);
            drop[1].room.select("join",start,host.invite());
            drop.pump_until(ctx,[&]{return drop[1].room.page(start).body.find("正在接收地图")!=std::string::npos;},
                            "rejoin after interrupted transfer");
        }
        RoomGroup<2> pair;
        auto& owner=pair[0].room;
        auto& receiver=pair[1].room;
        owner.bind_maps(author);
        receiver.bind_maps(empty);
        owner.select("host",d);
        check(owner.active(),"large room creation");
        pair.env.hub->max_chunk=4093;
        receiver.select("join",start,owner.invite());
        pair.pump_until(ctx,[&]{
            auto text=receiver.page(start).body;
            return text.find("正在接收地图")!=std::string::npos && text.find("  0%")==std::string::npos;
        },"nonzero progress");
        check(pair[1].enabled(start,"ask-leave") && !pair[0].enabled(d,"start"),"cancellable pending map");
        receiver.select("ask-leave",start);
        receiver.select("leave",start);
        pair.pump_until(ctx,[&]{return owner.hud().find("1 人")!=std::string::npos;},"cancel releases slot");
        check(!receiver.active() && !receiver.pending_map() && empty.maps().empty(),"cancel discards partial map");
        receiver.select("join",start,owner.invite());
        const auto deadline=std::chrono::steady_clock::now()+55s;
        while(!receiver.pending_map() && receiver.active() && std::chrono::steady_clock::now()<deadline) {
            pair.tick_all(ctx);
            std::this_thread::sleep_for(1ms);
        }
        auto temp=receiver.pending_map();
        check(temp && temp->temporary && temp->canonical==big->canonical && temp->hash==big->hash &&
              receiver.begin_map_load()==big->desc.id && receiver.accept_map(scene),"large map integrity and handoff");
        receiver.map_loaded(d);
        auto both=[&](size_t)->const auto&{return d;};
        pair.pump_until(both,[&]{return pair[1].enabled(d,"ready");},"large map ready");
        receiver.reconnect();
        pair.tick_all(both);
        check(receiver.reconnecting(),"large map reconnect started");
        pair.pump_until(both,[&]{return !receiver.reconnecting() && pair[1].enabled(d,"ready");},
                        "reuse checked map before seat expires",40);
        check(!receiver.pending_map(),"reconnect does not reload scene");
        check(empty.maps().empty() && !fs::exists(root/"empty/maps.json"),"large map is temporary");
        std::cout<<"[PASS] "<<big->canonical.size()<<" bytes, progress, cancel, rejoin and fragmented PACK2 transfer\n";
    }
    std::cout<<"[PASS] shared fixed maps, fragmented transfer, conflicts, malformed data, long IDs, revisions, late join, shutdown\n";
}

void test_cruise_flow(BudgetContext ctx) {
    RoomGroup<3> g;
    auto& host=g[0].room;
    ctx.traffic=3;
    host.select("host",ctx);
    const auto invite=host.invite();
    ctx.traffic=0;
    auto context=[&](size_t)->const BudgetContext& {return ctx;};
    TrafficSystem systems[3];
    double t[]{0,0,0};
    for(auto& system:systems) system.load("assets/traffic","bloomsbury");
    g[0].rider.position={5000.,0.,-5000.};
    g[0].rider.heading=1.3;
    auto sync=[&] {
        for(int i=0;i<3;++i) if(g[i].room.seat()>=0)
            check(g[i].room.sync_traffic(systems[i],g[i].rider,t[i]),"traffic exchange");
    };
    sync();
    check(systems[0].density()==3 && !systems[0].actors().empty(),"missing host fleet");
    auto verify=[&](int id,double seconds) {
        t[0]=seconds;
        g.pump_until(context,[&]{sync();return t[id]==seconds;},"late traffic");
        const auto& fleet=systems[0].actors();
        check(systems[id].actors().size()==fleet.size(),"wrong actor count");
        for(size_t i=0;i<fleet.size();++i) {
            auto& a=fleet[i]; auto& b=systems[id].actors()[i];
            auto pa=traffic_position(a,seconds),pb=traffic_position(b,seconds);
            check(a.kind==b.kind && a.work_site==b.work_site && bool(pa)==bool(pb) &&
                  (!pa || (std::abs(pa->point.x-pb->point.x)<1e-4 && std::abs(pa->point.z-pb->point.z)<1e-4)),
                  "cruise pose mismatch");
        }
    };
    g[1].room.select("join",ctx,invite);
    verify(1,1.5);
    g[2].room.select("join",ctx,invite);
    verify(2,3.);
    g[1].room.reconnect();
    g.pump_until(context,[&]{return g[1].room.reconnecting();},"cruise outage");
    verify(1,4.);
    // A real RIDE observation, including the reconnecting seat, drives the
    // host's contact solver. A third seat receives the displaced body via FLOW.
    auto& world=ctx.world;
    const auto params=load_sim_params("assets/physics/ride.json");
    auto& owner=g[0].rider;
    auto& visitor=g[1].rider;
    bool found=false;
    for(const auto& a:systems[0].actors()) {
        auto p=traffic_position(a,4.);
        const auto later=traffic_position(a,4.25);
        if(!p || p->entering || p->opacity<1 || !later || later->entering || later->opacity<1 ||
           a.role==TrafficActor::Cone ||
           traffic_speed(a,4.)<1 || std::hypot(p->point.x-owner.position.x,p->point.z-owner.position.z)<60) continue;
        const double x=p->forward.x*a.direction,z=p->forward.z*a.direction;
        const double edge=a.half_l+visitor.traffic_radius()-.09;
        visitor.position={p->point.x+edge*x,traffic_elevation(world,*p)+kRoadY,p->point.z+edge*z};
        visitor.heading=std::atan2(-z,-x);
        visitor.speed=6;
        found=true;
        break;
    }
    check(found,"no eligible moving traffic");
    g.env.clock->advance_ms(80);
    g.tick_all(context);
    g.tick_all(context);
    host.observe_traffic(systems[0]);
    auto step=[&](double now) {
        auto pos=owner.position;
        systems[0].resolve(owner,pos.x,pos.z,now,world,params,[](double,double){return true;});
    };
    step(4.);
    check(owner.traffic.active && !owner.traffic.impacts,"visitor observation failed to move traffic independently");
    // Keep a witness in range. With all riders gone, far-field retirement
    // intentionally discards local vehicle motion.
    visitor.speed=0;
    visitor.position.x+=12.;
    g.env.clock->advance_ms(80);
    g.tick_all(context);
    g.tick_all(context);
    host.observe_traffic(systems[0]);
    for(int k=1;k<=24;++k) step(4.+k/120.);
    verify(2,4.2);
    check(g[2].rider.traffic.active>0 && g[2].rider.traffic.active==owner.traffic.active,
          "observer lost collision snapshot");
    host.select("traffic",ctx);
    g.pump_until(context,[&]{sync();return systems[1].actors().empty() && systems[2].actors().empty();},"traffic off");
    check(systems[0].actors().empty(),"host did not stop traffic");
    // A map without traffic data is valid even when the host requests traffic.
    for(auto& s:systems) s={};
    host.select("traffic",ctx);
    t[0]=5;
    sync();
    t[0]=6;
    g.pump_until(context,[&]{sync();return t[1]==6 && t[2]==6;},"empty traffic map");
    for(auto& s:systems) check(s.density()==0 && s.actors().empty(),"phantom traffic");
}

void run() {
    const std::string root = "assets/maps/bloomsbury/";
    MapWorldQuery world(root + "world.fzwq");
    const auto courses = load_official_courses(world, root + "official.json");
    WorkshopNetwork network(parse_json_file(root + "workshop.json"));
    const auto bedford = network.build({"560.1,361.3", "669.2,512.6"}).make_trial(world, "team-bedford", "贝德福德短程");
    const auto reverse = network.build({"560.1,361.3", "669.2,512.6"}).make_trial(world, "team-bedford", "贝德福德短程", true);
    const BudgetContext ctx{world, courses, &courses.front().route, VehicleId::Bike, {}, false, 0};
    auto owner = ctx;
    owner.parts = vehicle_presets(VehicleId::Bike).at(1).parts;
    const auto skin = parse_skin(to_json_string(parse_json_file("tools/skin/example.json")));

    test_wire_motion_validation(ctx);
    test_cruise_flow(ctx);
    test_speed_invites(ctx);
    auto speed_ctx=ctx;
    speed_ctx.selected=&bedford;
    test_speed_settlement(speed_ctx);
    test_map_handshake_and_swap(ctx, owner, world);
    test_free_ride_and_skins(ctx, owner, skin);
    test_builds_bike_and_trail(ctx, owner);
    test_four_player_bo3_and_rematch(world, ctx, owner, bedford, reverse, skin);
    test_reconnect_grace_expiry(ctx);
    test_tuning_deadline_and_blind(ctx);
    test_district_catalog_and_duel(ctx);
    test_chase_mechanics_and_scoring(ctx);
    test_real_tcp_loopback_smoke(ctx, skin);
}

} // namespace

int main(int argc,char** argv) {
    try {
        if((argc==3 || argc==4) && std::string_view(argv[1])=="--room-maps") {
            test_room_maps(argv[2],argc==4?argv[3]:"");
            return 0;
        }
        run();
        std::cout << "[PASS] deterministic in-memory + virtual-clock FriendsRoom suite (wire motion, cross-map swap, free ride, skins, bike/trail builds, 4-rider BO3, 15s reconnect grace & expiry, tuning deadline stock fallback, blind, 6 district scenes, chase lock/cloak/scoring) + real TCP loopback smoke\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] " << e.what() << '\n';
        return 1;
    }
}
