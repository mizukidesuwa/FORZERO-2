#pragma once
#include <string>
#include <vector>

namespace forzero {
struct JourneyRow {
    std::string title, detail = {}, id = {};
    bool enabled = true;
};
struct JourneyPage {
    std::string title, subtitle = {}, body = {};
    std::vector<JourneyRow> rows = {};
    enum Format { Default, Dialogue, Message, Home } format=Default;
};
// The renderer reports the page boundaries after wrapping at the actual font size.
struct JourneyView {
    JourneyPage page;
    int focus = 0, sheet = 0, pages = 1;
    bool reveal = false;
    std::vector<int> sheets;
    void move(int dir) {
        if (sheets.empty()) return;
        const int count = int(sheets.size());
        for (int i=0; i<count; ++i) {
            focus = (focus + count + dir) % count;
            if (page.rows[focus].enabled) { reveal = true; return; }
        }
    }
    void turn(int dir) {
        if (sheet + dir < 0 || sheet + dir >= pages) return;
        sheet += dir;
        reveal = false;
        for (int i=0; i<int(sheets.size()); ++i)
            if (sheets[i] == sheet && page.rows[i].enabled) { focus=i; break; }
    }
};
} // namespace forzero
