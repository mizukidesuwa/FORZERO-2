#include "career/runtime.hpp"
#include "career/itinerary.hpp"
#include <iostream>

using namespace forzero::career;
namespace {
void expect(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}
Timeline trip(bool jump) {
    Timeline t;
    // Deliberately enqueue out of chronological order. No UI, map or school assets.
    t.schedule({"departure",40},{{"gate","open"}},{{"route","departed"}});
    t.schedule({"opening",10}, {}, {{"gate","open"}});
    t.schedule({"join",10,30,Phase::Pending},{{"gate","open"}});
    t.schedule({"other",10,50,Phase::Pending});
    t.schedule({"impossible",35},{{"gate","closed"}});
    expect(!t.respond("join","yes",false),"future invitation accepted");
    if (!jump) for (int i=0;i<40;++i) t.advance(i);
    t.advance(40);
    return t;
}
}

int main() try {
    constexpr Stop tour[]={{"stage",10,12},{"pit",18,24}};
    const Itinerary route{tour};
    expect(!route.present(9) && route.next_change(9)==10 && route.present(10)==&tour[0] &&
           route.next_change(10)==12 && !route.present(12) && route.next(12)==&tour[1] &&
           route.present(18)==&tour[1] && !route.next(24) && !route.next_change(24),"itinerary boundary");
    Timeline blank;
    blank.advance(30);
    expect(blank.unread()==0,"empty world");
    for (int hz : {30,60,120,240}) {
        Timeline clock;
        clock.schedule({"test",2,3,Phase::Pending});
        for (int i=0;i<3*hz;++i) {
            clock.tick(1./hz);
            if (i+1==2*hz) expect(clock.find("test") && clock.find("test")->pending(),"fractional delivery");
        }
        expect(!clock.respond("test","yes",false),"fractional expiry");
    }
    auto t=trip(true), stepped=trip(false);
    expect(t.entries().size()==4 && stepped.entries().size()==4 && t.facts()==stepped.facts() &&
           t.matches({{"route","departed"}}),"clock skipped a rule");
    for (size_t i=0;i<t.entries().size();++i) {
        const auto& a=t.entries()[i];
        const auto& b=stepped.entries()[i];
        expect(a.id==b.id && a.status==b.status && a.at==b.at,"jump order");
    }
    expect(t.find("join")->status==Phase::Expired && !t.respond("join","yes",false),"expired");
    expect(t.respond("other","yes",false) && !t.respond("other","no",true),"repeated response");
    expect(t.find("other")->outcome==Outcome::None,"intent treated as attendance");
    expect(t.finish("other",Outcome::Failed) && !t.finish("other",Outcome::Completed) &&
           t.find("other")->reply=="yes","duplicate outcome or lost reply");
    t.schedule({"boundary",40,41,Phase::Pending});
    t.advance(41);
    expect(!t.respond("boundary","yes",false),"exclusive deadline");
    t.schedule({"open",41,50,Phase::Pending});
    expect(t.respond("open","no",true) && t.finish("open",Outcome::Completed) &&
           t.find("open")->status==Phase::Declined,"changed plans erased original response");
    Event a{"a",45}, b{"b",45};
    a.scope="one"; b.scope="two";
    t.schedule(a); t.schedule(b); t.close_scope("one"); t.advance(46);
    expect(!t.find("a") && t.find("b"),"scope isolation");
    bool rejected=false;
    try { t.advance(12); } catch(const std::runtime_error&) { rejected=true; }
    expect(rejected && t.now()==46,"time reversal");
    Arrival stop;
    expect(!stop.observe("a",true,0,.6) && !stop.observe("b",true,0,.1) &&
           !stop.observe("b",true,-1.16,.6) && !stop.observe("b",true,0,.64) &&
           !stop.observe("b",false,0,.1) && stop.observe("b",true,1.15,.65),"arrival continuity");
    std::cout<<"Independent career clock, conditions, outcomes and arrival passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
