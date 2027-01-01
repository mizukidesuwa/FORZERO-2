#include "race/venues.hpp"
#include "race/phone.hpp"
#include "race/arcade.hpp"
#include "world/city_map.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using namespace forzero;

void check(bool ok, std::string_view message) {
    if (!ok) throw std::runtime_error(std::string(message));
}

void catalog() {
    VenueSession session;
    double minute = 860;
    int total = 0, count = 0;
    for (std::string campus : {"whut", "bloomsbury", "yuehai"}) {
        MapWorldQuery world("assets/maps/" + campus + "/world.fzwq");
        const auto labels = city_labels(world);
        check(session.count(campus) == 0, "free ledger leaked across maps");
        auto featured=session.places(campus,{},true).phone.offer;
        auto shops=map_venues(campus);
        check(!featured.item.empty() && std::any_of(shops.begin(),shops.end(),[&](const auto& shop) {
            return shop.name==featured.shop && std::any_of(shop.items.begin(),shop.items.end(),[&](const auto& item) {
                return item.name==featured.item && featured.price==venue_amount(campus,item.price);
            });
        }), "local shop and current price");
        double cost = 0;
        for (const auto& v : map_venues(campus)) {
            ++total;
            check(std::any_of(labels.begin(), labels.end(), [&](const CityLabel& l) {
                return l.kind == CityLabel::Venue && l.id == v.id && l.name == v.name && l.radius == v.radius &&
                       l.x == v.x && l.z == v.z && l.category == v.category;
            }), v.name);
            Vec3 pos{v.x, world.ride_elevation(v.x,v.z)+kRoadY, v.z};
            check(session.places(campus, pos, true).rows.at(0).id == v.id, "nearest venue");
            check(!session.enter(world, pos, -1.151), "speed");
            const Vec3 above{pos.x,pos.y+1.1,pos.z};
            check(!nearby_venue(world,above,0) && session.prompt(world,above,0).empty() &&
                  !session.enter(world,above,0),"service from another floor");
            check(!session.prompt(world, pos, -1.15).empty() && session.enter(world, pos, 1.15), "enter");
            check(session.id() == v.id, v.id);
            for (const auto& item : v.items) {
                ++count;
                auto before = session.count(campus);
                session.choose("unknown", minute);
                check(session.count(campus) == before, "unknown item");
                const auto action = session.choose(v.arcade ? "skip" : item.id, minute);
                if (!v.arcade) {
                    check(action == VenueAction::Stay, "card closed early");
                    check(session.page(minute).body.find(item.reply) != std::string::npos, item.id);
                }
                check(session.count(campus) == before + 1 && minute == 860, "free clock and receipt");
                cost += item.price;
                const auto receipt = session.places(campus, pos, true);
                check(receipt.body.starts_with(std::string(v.name) + "　" + std::string(item.name)), "receipt order");
                check(receipt.subtitle.find(venue_amount(campus, cost)) != std::string::npos, "total");
                check(std::count(receipt.body.begin(), receipt.body.end(), '\n') <= 7, "receipt length");
            }
            session.close();
        }
    }
    check(total == 50 && count == 92 && session.count("whut") == 53, "catalog coverage");
    check(venue_amount("bloomsbury", 3.5) == "£3.50" && venue_amount("whut", 4) == "¥4", "currency");
    MapWorldQuery whut("assets/maps/whut/world.fzwq");
    check(!session.enter(MapWorldQuery("assets/maps/gdut/world.fzwq"), {}, 0), "unavailable campus");
    check(!session.enter(whut, {-774,0,90.51}, 0) &&
          session.enter(whut, {-774,0,90.5}, 0), "trigger radius");
    check(session.page(869.9).rows.at(0).id == "reganmian" &&
          session.page(870).rows.at(0).id == "lotus-soup", "time preference");
    minute = 1000;
    session.choose("reganmian", minute);
    check(session.count("whut") == 54 && minute == 1000, "out-of-period meal");
    check(session.enter(whut, {-1260,0,1119}, 0) && session.arcade_replay(), "repeat take");
    session.close();
    check(session.enter(whut, {-1260,0,1119}, 0) && session.arcade_replay(), "cancelled repeat");
    check(session.choose("skip", minute) == VenueAction::ArcadeFinished &&
          session.enter(whut, {-1260,0,1119}, 0) && !session.arcade_replay(), "toggle take");
}

void performance() {
    struct Reference { double t; bool replay, partner; double fields[11]; int hits; };
    static constexpr Reference poses[]{
        #include "arcade_reference.inc"
    };
    double max_error=0;
    for(const auto& ref:poses) {
        auto p=arcade::pose(ref.t,ref.replay,ref.partner);
        auto a=p.hands[0], b=p.hands[1];
        double values[]={a.x,a.y,a.z,b.x,b.y,b.z,p.weight,p.dip,p.turn,p.look,p.phone};
        int mask=0;
        for(int i=0;i<p.count;i++)mask|=1<<p.hits[i].pad;
        check(mask==ref.hits,"cabinet contact mismatch");
        for(int i=0;i<11;i++) {
            const double err=std::abs(values[i]-ref.fields[i]);
            if(!(err<1e-12))throw std::runtime_error("Pose mismatch at "+std::to_string(ref.t));
            max_error=std::max(max_error,err);
        }
    }
    for(bool second:{false,true})for(double dt:{.09,.05,1./120}) {
        int hits=0,alerts=0;
        for(double t=0;t<21;t+=dt)arcade::cues(second,t,t+dt,[&](bool message){ ++(message?alerts:hits); });
        check(hits==(second?49:45) && alerts==1,"missed or doubled cue");
    }
    std::cout<<std::size(poses)<<" arcade poses, maximum error "<<max_error<<"\n";
}

void story() {
    MapWorldQuery whut("assets/maps/whut/world.fzwq");
    VenueSession session;
    VenueLedger diary;
    double minute = 1375;
    check(session.enter(whut, {-478,0,186}, 0), "library");
    session.choose("library-coffee", minute, &diary);
    check(minute == 1380 && diary.total() == 12 && diary.purchases.front().minute == 1375, "lights out");
    check(session.choose("study", minute, &diary) == VenueAction::Library, "study action");
    check(session.enter(whut, {-853,0,70}, 0), "dorm");
    session.choose("dorm-water", minute, &diary);
    check(session.choose("sleep", minute, &diary) == VenueAction::Sleep && minute == 1380, "recap");
    check(session.count("whut") == 0 && !session.places("whut", {}, true, &diary).rows.at(0).enabled, "isolation");
    minute = 1000;
    session.play_arcade(false);
    session.choose("pause", minute, &diary);
    session.tick(1, minute, &diary);
    check(session.arcade_time() == 0, "pause");
    session.close();
    check(diary.purchases.size() == 2 && diary.total() == 12, "cancel");
    session.play_arcade(false);
    for (int i = 0; i < 419; ++i) check(session.tick(.05, minute, &diary) == VenueAction::Stay, "early finish");
    check(session.tick(.051, minute, &diary) == VenueAction::ArcadeFinished && minute == 1039, "end");
    check(diary.purchases.back().minute == 1039, "coin time");
    session.play_arcade(true);
    check(session.choose("skip", minute, &diary) == VenueAction::ArcadeFinished && minute == 1113, "encore");
    session.choose("skip", minute, &diary);
    check(diary.total() == 20 && diary.purchases.size() == 4, "double coin");
    VenueLedger restored;
    auto data = to_json_string(diary.json());
    restored.load(parse_json(data));
    check(to_json_string(restored.json()) == data && restored.summary() == diary.summary(), "save");
    restored.load(parse_json(R"([{},null,{"venueId":"none","itemId":"none","price":-5}])"));
    check(restored.purchases.empty(), "invalid receipt");
}

void phone_integration() {
    MapWorldQuery whut("assets/maps/whut/world.fzwq");
    Phone phone;
    VenueSession session;

    // Free-ride purchase stays in free tab and never dirties story.
    check(session.enter(whut, {-478, 0, 186}, 0), "free library enter");
    auto free_res = session.choose("library-coffee", phone, 860);
    check(free_res.action == VenueAction::Stay && free_res.purchased && !free_res.story_dirty &&
          !free_res.open_dialogue && session.count("whut", phone) == 1 && phone.spending_total() == 0,
          "free ride venue purchase");
    auto free_leave = session.leave(phone);
    check(free_leave.action == VenueAction::Close && !free_leave.story_dirty && !free_leave.open_dialogue,
          "free ride venue leave");

    // Start story mode and verify integrated clock + ledger + action routing.
    phone.open(true);
    phone.page("whut", 0, 0);
    check(phone.select("start") == "start" && phone.active(), "start story");
    const double start_min = phone.exact_minute();
    check(session.count("whut", phone) == 0, "story tab isolated from free tab");
    check(session.enter(whut, {-478, 0, 186}, 0), "story library enter");
    check(!session.page(phone).rows.empty(), "story library page");
    auto coffee = session.choose("library-coffee", phone);
    check(coffee.action == VenueAction::Stay && coffee.purchased && coffee.story_dirty &&
          !coffee.open_dialogue && phone.exact_minute() > start_min &&
          phone.spending_total() == 12 && session.count("whut", phone) == 1,
          "story library purchase");
    auto study = session.choose("study", phone);
    check(study.action == VenueAction::Library && !study.purchased && study.story_dirty &&
          study.open_dialogue && phone.dialogue() && phone.page("whut", 0, 0).title == "南湖图书馆",
          "story library study routing");

    // Arcade leave & tick finish through Phone.
    session.play_arcade(false);
    auto cancelled = session.leave(phone);
    check(cancelled.action == VenueAction::Close && cancelled.story_dirty && !cancelled.purchased &&
          phone.spending_total() == 12, "story arcade cancel");
    session.play_arcade(false);
    VenueOutcome tick_res;
    for (int i = 0; i < 420; ++i) {
        tick_res = session.tick(.051, phone);
        if (tick_res.action != VenueAction::Stay) break;
    }
    check(tick_res.action == VenueAction::ArcadeFinished && tick_res.purchased && tick_res.story_dirty &&
          tick_res.open_dialogue && phone.spending_total() == 16 && session.count("whut", phone) == 2,
          "story arcade tick finish");

    // Dorm sleep routes directly into recap dialogue and advances to 23:00.
    check(session.enter(whut, {-853, 0, 70}, 0), "story dorm enter");
    auto sleep = session.choose("sleep", phone);
    check(sleep.action == VenueAction::Sleep && sleep.story_dirty && sleep.open_dialogue &&
          phone.minute() == 1380 && phone.page("whut", 0, 0).title == "今日小结",
          "story dorm sleep routing");
}
} // namespace

int main() try {
    performance();
    catalog();
    story();
    phone_integration();
    std::cout << "50 venue entrances, 92 items, map tabs, story clock, diary reload, arcade and phone integration checked\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
