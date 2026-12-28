#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace forzero {
struct JourneyRow {
    std::string title, detail = {}, id = {};
    bool enabled = true;
    std::string stamp = {};
    int badge = 0;
};

// Presentation data is a snapshot. The phone and story own all actions.
struct HandsetContent {
    enum App { None, Ride, Stories, Workshop, Inbox, Chat, Schedule, Week, Place, Nearby, Confirm, Recap };
    App app = None;
    int weekday = -1;
    struct Bubble { std::string text, stamp = {}; bool mine = false; };
    std::vector<Bubble> bubbles;
    std::vector<std::string> mornings;
    std::string sender, preview, week_note;
    struct Receipt { std::string shop, item, price; };
    std::vector<Receipt> receipts;
    struct Offer { std::string item, price, shop; bool coffee=false; } offer;
};
struct JourneyPage {
    std::string title, subtitle = {}, body = {};
    std::vector<JourneyRow> rows = {};
    enum Format { Default, Dialogue, Message, Home, Lobby, Budget, Directory, Music, StoryLibrary, Store } format=Default;
    HandsetContent phone{};
    std::size_t members=std::string::npos;
    int rules=-1;
};
// Phone lists support continuous drag and wheel scrolling. Bounds use the
// normalized input viewport while offset/stride use the logical HUD canvas.
struct HandsetScroll {
    float left=0, right=0, top=0, bottom=0, canvas_height=0;
    float offset=0, limit=0, stride=0;
    bool opened=false, refocus=false;
    bool contains(float x,float y) const {
        return opened && x>=left && x<=right && y>=top && y<=bottom;
    }
    void by(float distance) {
        offset=std::clamp(offset+distance,0.f,limit);
        refocus=true;
    }
};

// The renderer reports the page boundaries after wrapping at the actual font size.
struct JourneyView {
    JourneyPage page;
    int focus = 0, sheet = 0, pages = 1;
    bool reveal = false, key_focus = false;
    std::vector<int> sheets;
    HandsetScroll scroll{};
    void move(int dir) {
        if (sheets.empty() || sheets.size()!=page.rows.size()) return;
        key_focus=true;
        const int count = int(sheets.size());
        for (int i=0; i<count; ++i) {
            focus = (focus + count + dir) % count;
            if (page.rows[focus].enabled) { reveal = true; return; }
        }
    }
    void turn(int dir) {
        if (scroll.limit>0) {
            scroll.by(dir*scroll.stride);
            reveal=false;
            return;
        }
        if (sheets.size()!=page.rows.size() || sheet + dir < 0 || sheet + dir >= pages) return;
        sheet += dir;
        reveal = false;
        for (int i=0; i<int(sheets.size()); ++i)
            if (sheets[i] == sheet && page.rows[i].enabled) { focus=i; break; }
    }
};
} // namespace forzero
