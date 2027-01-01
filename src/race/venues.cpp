#include "race/venues.hpp"
#include "race/phone.hpp"
#include "world/city_map.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace forzero {
namespace {
#include "race/venues_data.inc"

std::string price_tag(std::string_view campus, double price) {
    return price > 0 ? venue_amount(campus, price) : "免费";
}

const Venue* venue_by_id(std::string_view campus, std::string_view id) {
    for (const auto& venue : map_venues(campus))
        if (venue.id == id) return &venue;
    return nullptr;
}
} // namespace

std::span<const Venue> map_venues(std::string_view campus) {
    for (auto list : maps)
        if (list.front().campus == campus) return list;
    return {};
}

const Venue* nearby_venue(const MapWorldQuery& world, Vec3 pos, double speed) {
    if (!(std::abs(speed) <= stop_speed)) return nullptr;
    double best = std::numeric_limits<double>::infinity();
    const Venue* result = nullptr;
    for (const auto& v : map_venues(world.campus())) {
        if (std::abs(pos.x-v.x)>v.radius || std::abs(pos.z-v.z)>v.radius) continue;
        const double distance = std::hypot(pos.x - v.x, pos.z - v.z);
        if (distance>v.radius || distance>=best) continue;
        // A service can be used only at the same outdoor entrance as its map pin.
        for (const auto& pin : city_labels(world)) {
            if (pin.kind!=CityLabel::Venue || pin.id!=v.id || !pin.at_stop(world,pos,speed)) continue;
            result = &v;
            best = distance;
            break;
        }
    }
    return result;
}

std::string venue_amount(std::string_view campus, double price) {
    char text[48];
    std::snprintf(text, sizeof(text), campus == "bloomsbury" ? "£%.2f" : "¥%.0f", price);
    return text;
}

double VenueLedger::total() const {
    double sum = 0;
    for (const auto& p : purchases) sum += p.price;
    return sum;
}

std::string VenueLedger::summary(std::string_view campus) const {
    if (purchases.empty()) return {};
    return "今日消费 " + venue_amount(campus, total()) + "（" + std::to_string(purchases.size()) + " 项）";
}

JsonValue VenueLedger::json() const {
    JsonValue::Array entries;
    for (const auto& p : purchases) {
        entries.push_back(JsonValue::make_object({
            {"venueId", JsonValue::make_string(p.venue_id)}, {"venueName", JsonValue::make_string(p.venue_name)},
            {"itemId", JsonValue::make_string(p.item_id)}, {"itemName", JsonValue::make_string(p.item_name)},
            {"price", JsonValue::make_number(p.price)}, {"minute", JsonValue::make_number(p.minute)}}));
    }
    return JsonValue::make_array(std::move(entries));
}

void VenueLedger::load(const JsonValue& data) {
    purchases.clear();
    if (!data.is_array()) return;
    for (const auto& row : data.as_array()) {
        if (!row.is_object()) continue;
        auto venue = row.string_or("venueId", ""), item = row.string_or("itemId", "");
        double price = row.number_or("price", -1);
        if (venue.empty() || item.empty() || !std::isfinite(price) || price < 0) continue;
        purchases.push_back({venue, row.string_or("venueName", venue), item, row.string_or("itemName", item),
                             price, row.number_or("minute", 0)});
    }
}

const VenueLedger& VenueSession::ledger(std::string_view campus, const VenueLedger* story) const {
    if (story) return *story;
    static const VenueLedger empty;
    auto it = free_tabs.find(campus);
    return it == free_tabs.end() ? empty : it->second;
}

std::size_t VenueSession::count(std::string_view campus, const VenueLedger* story) const {
    return ledger(campus, story).purchases.size();
}

std::size_t VenueSession::count(std::string_view campus, const Phone& phone) const {
    return count(campus, phone.active_ledger());
}

JourneyPage VenueSession::places(std::string_view campus, Vec3 pos, bool can_navigate, const Phone& phone) const {
    return places(campus, pos, can_navigate, phone.active_ledger());
}

JourneyPage VenueSession::places(std::string_view campus, Vec3 pos, bool can_navigate, const VenueLedger* story) const {
    const auto& tab = ledger(campus, story);
    JourneyPage out{"地点与消费", tab.summary(campus)};
    out.phone.app=HandsetContent::Nearby;
    // Only advertise an item actually sold on this map. No price or copy of
    // the shop inventory is stored in the UI.
    struct Recommendation { std::string_view shop, item; bool coffee=false; };
    constexpr Recommendation local[]={{"baigang-shops","fruit-tea"},{"yunyuan-canteen","iced-lemon"},
                                      {"lychee","drink"},{"student-steps","counter",true}};
    for (auto card:local) {
        const auto* shop=venue_by_id(campus,card.shop);
        if (!shop) continue;
        if (!tab.purchases.empty() && tab.purchases.back().venue_id==card.shop &&
            tab.purchases.back().item_id==card.item) continue;
        auto item=std::find_if(shop->items.begin(),shop->items.end(),[&](const auto& it){return it.id==card.item;});
        if (item==shop->items.end()) continue;
        out.phone.offer={std::string(item->name),price_tag(campus,item->price),std::string(shop->name),card.coffee};
        break;
    }
    if (tab.purchases.empty()) out.body = "在路边标识旁停稳，即可查看可用服务。";
    const auto& items = tab.purchases;
    for (std::size_t i = 0; i < std::min<std::size_t>(items.size(), 8); ++i) {
        const auto& p = items[items.size() - 1 - i];
        if (i) out.body += '\n';
        auto amount=price_tag(campus,p.price);
        out.phone.receipts.push_back({p.venue_name,p.item_name,amount});
        out.body += p.venue_name + "　" + p.item_name + "  " + amount;
    }
    std::vector<std::pair<double, const Venue*>> sorted;
    for (const auto& venue : map_venues(campus))
        sorted.emplace_back(std::hypot(venue.x - pos.x, venue.z - pos.z), &venue);
    std::stable_sort(sorted.begin(), sorted.end(), [](auto a, auto b){ return a.first < b.first; });
    if (sorted.empty()) out.body = "这张地图还没有可停靠的地点。";
    for (auto [distance, v] : sorted) {
        auto detail = std::string(v->category) + "　" + std::string(v->district);
        out.rows.push_back({std::string(v->name), std::move(detail), std::string(v->id),
                            can_navigate && !story, std::to_string(std::lround(distance)) + " 米"});
    }
    return out;
}

std::string VenueSession::prompt(const MapWorldQuery& world, Vec3 pos, double speed) const {
    const auto* v = nearby_venue(world, pos, speed);
    if (!v) return {};
    if (v->arcade) return "打滴蜡DX";
    return "停靠 " + std::string(v->name);
}

bool VenueSession::enter(const MapWorldQuery& world, Vec3 pos, double speed) {
    close();
    active = nearby_venue(world, pos, speed);
    if (active && active->arcade) replay = next_take;
    return active != nullptr;
}

void VenueSession::play_arcade(bool second) {
    close();
    active = venue_by_id("whut", "dila-dx");
    replay = second;
}

double VenueSession::arcade_progress() const {
    return elapsed / duration;
}

void VenueSession::close() {
    active = nullptr;
    note.clear();
    elapsed = 0;
    replay = paused = false;
}

JourneyPage VenueSession::page(double minute, const VenueLedger* story) const {
    if (!active) return {};
    const auto& v = *active;
    if (v.arcade) {
        JourneyPage out{replay ? "再来一把" : "滴蜡DX", "维佳佰港城　双人机台　" + venue_amount(v.campus, v.items.front().price)};
        if (elapsed >= phone_time) out.body = replay ? "宿舍群　23 条未读　电量 6%" : "宿舍群　7 条未读　你到哪儿了？";
        else if (elapsed > 14.08 && elapsed < 15.27) out.body = "我按了啊";
        else if (elapsed < 2) out.body = replay ? "真是最后一把。" : "就打一把。";
        out.rows.push_back({paused ? "继续" : "暂停", {}, "pause"});
        out.rows.push_back({"跳过演出", "结算本局", "skip"});
        out.rows.push_back({"返回骑行", "取消本局，不记账", "leave"});
        return out;
    }
    JourneyPage out{std::string(v.name), std::string(v.category) + "　" + std::string(v.district), std::string(v.summary)};
    out.format=JourneyPage::Store;
    if (!note.empty()) out.body += "\n" + note;
    const auto summary = ledger(v.campus, story).summary(v.campus);
    if (!summary.empty()) out.body += "\n" + summary;
    unsigned period = 1;
    for (int limit : period_limits) if (minute >= limit) period <<= 1;
    // Stable preference, not a restriction. Out-of-period choices still work.
    for (bool preferred : {true, false}) {
        for (const auto& item : v.items) {
            if (bool(item.periods & period) != preferred) continue;
            auto detail = price_tag(v.campus, item.price);
            if (story && item.minutes) detail += "　" + std::to_string(item.minutes) + " 分钟";
            out.rows.push_back({std::string(item.name), std::move(detail), std::string(item.id)});
        }
    }
    if (story && v.id == "nanhu-library") out.rows.push_back({"晚自习选时与入座", {}, "study"});
    if (story && v.id == "zhiyuan-dorm")
        out.rows.push_back({minute < lights_out ? "休息到 23:00" : "查看今日小结", {}, "sleep"});
    out.rows.push_back({"继续骑行", {}, "leave"});
    return out;
}

void VenueSession::purchase(const VenueItem& item, double& minute, VenueLedger* story) {
    const auto& v = *active;
    auto& tab = story ? *story : free_tabs[v.campus];
    std::string name(item.name);
    if (v.arcade && replay) name = "滴蜡DX 再来一把";
    else if (v.arcade && story) name = "滴蜡DX 投币";
    const double before = minute;
    if (story && minute < lights_out)
        minute = std::min(lights_out, minute + (v.arcade ? game_minutes[replay] : item.minutes));
    // The school diary stamps ordinary orders on entry and arcade coins on finish.
    tab.purchases.push_back({std::string(v.id), std::string(v.name), std::string(item.id), name, item.price,
                             v.arcade ? minute : before});
    note = name + "（" + price_tag(v.campus, item.price) + "）　" + std::string(item.reply);
}

VenueAction VenueSession::choose(std::string_view row_id, double& minute, VenueLedger* story) {
    if (!active) return VenueAction::Close;
    if (row_id == "leave") {
        close();
        return VenueAction::Close;
    }
    if (active->arcade) {
        if (row_id == "pause") paused = !paused;
        if (row_id == "skip") {
            purchase(active->items.front(), minute, story);
            if (!story) next_take = !next_take;
            close();
            return VenueAction::ArcadeFinished;
        }
    } else {
        if (story && id() == "nanhu-library" && row_id == "study") {
            close();
            return VenueAction::Library;
        }
        if (story && id() == "zhiyuan-dorm" && row_id == "sleep") {
            close();
            return VenueAction::Sleep;
        }
        for (const auto& item : active->items) {
            if (item.id != row_id) continue;
            purchase(item, minute, story);
            break;
        }
    }
    return VenueAction::Stay;
}

VenueAction VenueSession::tick(double dt, double& minute, VenueLedger* story) {
    if (active && active->arcade && !paused) {
        elapsed += std::clamp(dt, 0., .09);
        if (elapsed >= duration) return choose("skip", minute, story);
    }
    return VenueAction::Stay;
}
JourneyPage VenueSession::page(const Phone& phone, double free_minute) const {
    return page(phone.active() ? phone.exact_minute() : free_minute, phone.active_ledger());
}

VenueOutcome VenueSession::choose(std::string_view row_id, Phone& phone, double free_minute) {
    const std::string_view campus = active ? active->campus : std::string_view{};
    const std::size_t before = campus.empty() ? std::size_t{0} : count(campus, phone);
    VenueOutcome out;
    if (phone.active()) {
        out.action = choose(row_id, *phone.mutable_minute(), phone.mutable_ledger());
        out.open_dialogue = phone.apply_venue_action(out.action);
        out.story_dirty = true;
    } else {
        out.action = choose(row_id, free_minute, nullptr);
    }
    if (!campus.empty()) out.purchased = count(campus, phone) != before;
    return out;
}

VenueOutcome VenueSession::tick(double dt, Phone& phone, double free_minute) {
    const std::string_view campus = active ? active->campus : std::string_view{};
    const std::size_t before = campus.empty() ? std::size_t{0} : count(campus, phone);
    VenueOutcome out;
    if (phone.active()) {
        out.action = tick(dt, *phone.mutable_minute(), phone.mutable_ledger());
        if (out.action != VenueAction::Stay) {
            out.open_dialogue = phone.apply_venue_action(out.action);
            out.story_dirty = true;
        }
    } else {
        out.action = tick(dt, free_minute, nullptr);
    }
    if (!campus.empty()) out.purchased = count(campus, phone) != before;
    return out;
}

VenueOutcome VenueSession::leave(Phone& phone) {
    close();
    VenueOutcome out{VenueAction::Close};
    if (phone.active()) {
        out.open_dialogue = phone.apply_venue_action(VenueAction::Close);
        out.story_dirty = true;
    }
    return out;
}
} // namespace forzero
