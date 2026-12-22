#include "race/venues.hpp"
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
            Vec3 pos{v.x, 0, v.z};
            check(session.places(campus, pos, true).rows.at(0).id == v.id, "nearest venue");
            check(!session.enter(campus, pos, -1.151), "speed");
            check(!session.prompt(campus, pos, -1.15).empty() && session.enter(campus, pos, 1.15), "enter");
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
    check(!session.enter("gdut", {}, 0), "unavailable campus");
    check(!session.enter("whut", {-774,0,90.51}, 0) &&
          session.enter("whut", {-774,0,90.5}, 0), "trigger radius");
    check(session.page(869.9).rows.at(0).id == "reganmian" &&
          session.page(870).rows.at(0).id == "lotus-soup", "time preference");
    minute = 1000;
    session.choose("reganmian", minute);
    check(session.count("whut") == 54 && minute == 1000, "out-of-period meal");
    check(session.enter("whut", {-1260,0,1119}, 0) && session.arcade_replay(), "repeat take");
    session.close();
    check(session.enter("whut", {-1260,0,1119}, 0) && session.arcade_replay(), "cancelled repeat");
    check(session.choose("skip", minute) == VenueAction::ArcadeFinished &&
          session.enter("whut", {-1260,0,1119}, 0) && !session.arcade_replay(), "toggle take");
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
    VenueSession session;
    VenueLedger diary;
    double minute = 1375;
    check(session.enter("whut", {-478,0,186}, 0), "library");
    session.choose("library-coffee", minute, &diary);
    check(minute == 1380 && diary.total() == 12 && diary.purchases.front().minute == 1375, "lights out");
    check(session.choose("study", minute, &diary) == VenueAction::Library, "study action");
    check(session.enter("whut", {-853,0,70}, 0), "dorm");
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
} // namespace

int main() try {
    performance();
    catalog();
    story();
    std::cout << "50 venue entrances, 92 items, map tabs, story clock, diary reload and arcade checked\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
