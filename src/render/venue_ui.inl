// Compact two-cabinet performance. Both rings follow the original hit track.
void draw_arcade(Canvas& c, const VenueSession& venues, float x, float y, float width, float height) {
    struct Pad { float x, y; };
    struct Beat { double time; int pad; bool partner; };
    #include "race/venue_beats.inc"
    const auto beats = venues.arcade_replay() ? std::span<const Beat>(encore) : std::span<const Beat>(opening);
    const double t = venues.arcade_time();
    constexpr Color mint{.34f,1,.86f,1}, pink{1,.41f,.55f,1}, gold{1,.75f,.34f,1};
    const float mid = x+width*.5f, cy = y+height*.46f, r = std::min(width*.115f, height*.33f);
    c.box(x,y,width,height,{.08f,.098f,.18f,1},10);
    auto dot = [&](float u, float v, float radius, Color color) {
        c.box(u-radius,v-radius,2*radius,2*radius,color,radius);
    };
    for (bool partner : {false, true}) {
        const Color accent = partner ? pink : mint;
        const float cx = mid + (partner ? 1 : -1)*width*.28f;
        dot(cx,cy,r+7,{accent.r,accent.g,accent.b,.12f});
        dot(cx,cy,r+1.6f,accent);
        dot(cx,cy,r,{.04f,.06f,.14f,1});
        dot(cx,cy,r*.56f,{accent.r,accent.g,accent.b,.12f});
        for (auto p : pads) dot(cx+r*p.x,cy+r*p.y,3.4f,accent);
        int hits = 0;
        for (auto b : beats) {
            if (partner != b.partner) continue;
            const float age = float(t - b.time);
            if (age >= 0) ++hits;
            if (age < -.6f || age > .26f) continue;
            const auto p = pads[b.pad];
            const float d = r*(1+std::min(age,0.f));
            if (age >= 0) dot(cx+d*p.x,cy+d*p.y,5+22*age,{1,.87f,.62f,.86f-age*3.2f});
            dot(cx+d*p.x,cy+d*p.y,3.8f,age < 0 ? gold : white);
        }
        c.text(cx,cy+6,18,hits ? to_string(hits) : (partner ? "2P" : "1P"),white,Face::Sport,.5f);
    }
    c.text(mid,cy-1,21,"DX",gold,Face::Sport,.5f);
    c.text(mid,cy+17,13,fmt("%.1f s",t),dim,Face::Body,.5f);
    c.rect(x+12,y+height-8,width-24,3,hair);
    c.rect(x+12,y+height-8,(width-24)*float(venues.arcade_progress()),3,mint);
}
