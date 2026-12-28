#include "race/package_reader.hpp"
#include "race/story_economy.hpp"
#include "world/map_library.hpp"
#include "race/career.hpp"
#include "world/roadside.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <set>

namespace forzero {
namespace {
using J = JsonValue;
using Ids = std::set<std::string>;
using std::string;
using std::string_view;

// Mirrors data/career-actions.js and race/story-package.js. External authors
// cannot opt into built-in-only actions such as campus-ride.
constexpr std::size_t max_bytes = 128000;

void require(bool valid, const string& reason) {
    if (!valid) throw std::runtime_error(reason);
}

bool valid_id(string_view id, bool revision = false) {
    if (id.empty() || id.size() > 64) return false;
    auto alnum = [&](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
               (revision && c >= 'A' && c <= 'Z');
    };
    return alnum(id.front()) && std::all_of(id.begin(), id.end(), [&](char c) {
        return alnum(c) || c == '-' || c == '.' || (revision && c == '_');
    });
}

bool nonempty(string_view s) {
    // Package limits count UTF-16 code units, including both halves of emoji.
    bool visible = false;
    int units = 0;
    for (std::size_t i = 0; i < s.size();) {
        unsigned cp = static_cast<unsigned char>(s[i++]);
        const int more = cp < 128 ? 0 : cp < 194 ? -1 : cp < 224 ? 1 : cp < 240 ? 2 : cp <= 244 ? 3 : -1;
        if (more < 0 || i + more > s.size()) return false;
        if (more) cp &= 63u >> more;
        for (int j = 0; j < more; ++j) {
            auto b = static_cast<unsigned char>(s[i++]);
            if ((b & 192) != 128) return false;
            cp = (cp << 6) | (b & 63);
        }
        if ((more == 2 && cp < 2048) || (more == 3 && cp < 65536) || cp > 0x10ffff ||
            (cp >= 0xd800 && cp <= 0xdfff)) return false;
        units += cp > 65535 ? 2 : 1;
        if (units > 1200) return false;
        bool space = (cp >= 9 && cp <= 13) || cp == 32 || cp == 160 || cp == 0x1680 ||
                     (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 || cp == 0x2029 ||
                     cp == 0x202f || cp == 0x205f || cp == 0x3000 || cp == 0xfeff;
        visible |= !space;
    }
    return visible;
}

bool clock_time(string_view s) {
    return s.size() == 5 && s[2] == ':' && s.substr(0, 2) < "24" && s[3] <= '5' &&
           s.substr(0, 2).find_first_not_of("0123456789") == s.npos &&
           s.substr(3).find_first_not_of("0123456789") == s.npos;
}

const J::Array& rows(const J& obj, string_view field, std::size_t limit, bool required = false) {
    static const J::Array empty;
    auto* list = obj.find(field);
    if (!list && !required) return empty;
    require(list && list->is_array() && list->arr_val.size() <= limit &&
            (!required || !list->arr_val.empty()), "清单缺失或数量无效 " + string(field));
    return list->arr_val;
}

string field(const J& obj, string_view name) { return obj.string_or(name, ""); }

void add_id(Ids& ids, const J& row, string_view key = "id") {
    auto id = field(row, key);
    require(valid_id(id) && ids.insert(id).second, "标识无效或重复 " + id);
}

// Use the author's id when possible, and a one-based position even for missing ids.
template<class F>
void inspect_rows(const J::Array& items, string_view label, F inspect, string_view key = "id") {
    std::size_t index = 0;
    for (const auto& row : items) {
        ++index;
        try {
            require(row.is_object(), "应为对象");
            inspect(row);
        } catch (const std::runtime_error& e) {
            const string id = key.empty() ? "" : field(row,key);
            throw std::runtime_error(string(label) + std::to_string(index) +
                (valid_id(id) ? " " + id : "") + "  " + e.what());
        }
    }
}

} // namespace

career::Facts story_facts(const JsonValue& row, std::string_view field) {
    career::Facts facts;
    if (const auto* obj = row.find(field)) {
        for (const auto& [key, value] : obj->as_object()) {
            require(valid_id(key) && value.is_string() && nonempty(value.str_val) &&
                    facts.emplace(key, value.str_val).second, "状态键或值无效 " + key);
        }
    }
    return facts;
}

namespace {
class StoryValidator {
    bool modern = false, archive_only=false, economy=false;
    Ids apps, people, threads, schedule, mail, nodes;
    std::map<string, MapWorldQuery> worlds;


    void need(const string& app) const {
        require(modern && apps.contains(app), "未声明应用 " + app);
    }

    MapWorldQuery* map(const J& p, bool check_site) {
        auto id = field(p, "mapId"), rev = field(p, "mapRevision");
        // The native landmark catalog covers all eight bundled maps. Check
        // membership before ever constructing an asset path from a package.
        auto sites = roadside_landmarks(id, rev);
        auto local=installed_map(id,rev);
        require(valid_id(id) && valid_id(rev,true),"地图标识或修订无效");
        if(!local && sites.empty()) {
            // A removed optional map must not prevent backup of unrelated work.
            // Opening or installing the story still requires the exact revision.
            require(archive_only && !find_map_desc(build_map_catalog(),id) && id.size()<=48 &&
                id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==id.npos,
                "请先安装地图 "+id+"@"+rev);
            if(check_site) require(valid_id(field(p,"landmarkId")),"地标标识无效");
            return nullptr;
        }
        auto& world = worlds.try_emplace(id+"@"+rev, local?local->desc.world_path:"assets/maps/" + id + "/world.fzwq").first->second;
        require(world.campus() == id && world.map_revision() == rev, "地图修订不匹配 " + id);
        if (check_site) {
            auto landmark = field(p, "landmarkId");
            require(valid_id(landmark) && std::any_of(sites.begin(), sites.end(), [&](auto& s) {
                return s.id == landmark;
            }), "地标不可用 " + landmark);
        }
        return &world;
    }

    void place(const J& row) {
        need("map");
        require(row.has("place"), "缺少地点");
        map(row.at("place"), true);
    }

    void next(const J& row, string_view key = "next") const {
        auto id = field(row, key);
        require(nodes.contains(id), string(key) + " 找不到本章节点 " + id);
    }

    enum class Site { Book, Other, Node, Notification, Reply, Choice, Branch };
    void rules(const J& row, Site site) const {
        Ids seen;
        for (const auto& [key, value] : row.as_object()) {
            if (key == "economy") {
                require(site == Site::Book && economy && seen.insert(key).second, "经济配置只可在第三版作品顶层声明一次");
                continue;
            }
            if (key == "income" || key == "fee" || key == "minBalance") {
                const bool option = site == Site::Choice || site == Site::Reply || site == Site::Branch;
                require(economy, key + " 需要第三版作品和 economy 配置");
                require((option || (site == Site::Node && key == "income")) && seen.insert(key).second,
                        key + " 位置无效或重复");
                require(story_economy::amount(value), key + " 金额无效");
                continue;
            }
            if (key != "when" && key != "setFacts" && key != "afterSeconds" && key != "stay") continue;
            require(modern && site != Site::Book && site != Site::Other && seen.insert(key).second, "字段位置、版本或数量无效 " + key);
            if (key == "afterSeconds") {
                const double delay = value.is_number() ? value.as_number() : -1;
                require(site == Site::Notification && delay >= 0 && delay <= 86400 && std::floor(delay) == delay, "通知延时无效");
            } else if (key == "stay") {
                require(site == Site::Reply && value.is_bool() && value.bool_val != row.has("next"), "原地回复与后继冲突");
            } else {
                require((key != "when" || site != Site::Node) && value.is_object() &&
                        !story_facts(row,key).empty(), "条件或状态无效 " + key);
            }
        }
    }

    void options(const J& row, bool replies) const {
        Ids seen;
        inspect_rows(rows(row, "options", 12, true), replies ? "回复" : "选项", [&](const J& opt) {
            add_id(seen, opt, "optionId");
            require(nonempty(field(opt, "text")) && (!replies || !opt.has("decline") || opt.at("decline").is_bool()),
                    "回复或选项无效");
            rules(opt, replies ? Site::Reply : Site::Choice);
            if (!opt.bool_or("stay",false)) next(opt);
        }, "optionId");
    }

    void presentation(const J& node, const string& type) {
        if (node.has("status"))
            require(modern && type != "end" && schedule.contains(field(node, "status")), "找不到日程 " + field(node,"status"));
        if (node.has("presentation") || node.has("conversation") || node.has("place")) {
            auto mode = field(node, "presentation");
            require(modern && (type == "choice" || type == "dialogue") &&
                    (mode == "phone" || (mode == "dialogue" && !node.has("conversation") && !node.has("place"))),
                    "表现方式无效");
            if (mode == "phone") {
                need("messages");
                require(threads.contains(field(node, "conversation")), "找不到会话 " + field(node,"conversation"));
                require(nonempty(field(node, "text")), "会话内容无效");
                if (node.has("place")) place(node);
            }
        }
        if (node.has("notifications")) need("messages");
        inspect_rows(rows(node, "notifications", 96), "通知", [&](const J& message) {
            add_id(mail, message);
            rules(message, Site::Notification);
            double expiry = message.number_or("expiresAfter", message.has("expiresAfter") ? 0 : 1);
            require(threads.contains(field(message, "conversation")), "找不到会话 " + field(message,"conversation"));
            require(type != "end" &&
                    nonempty(field(message, "text")) && mail.size() <= 96 &&
                    expiry > 0 && expiry <= 86400 && expiry == std::floor(expiry), "通知无效或超限");
            if (message.has("place")) place(message);
            if (message.has("options")) options(message, true);
        });
    }

    void activity(const J& node) {
        auto action = field(node, "action");
        bool trial = action == "time-trial", site = action == "visit" || action == "courier";
        require((trial || site || action == "travel") && node.has("parameters"), "未登记的活动或缺少参数 " + action);
        if (action == "visit") need("map");
        const auto& p = node.at("parameters");
        auto* world = map(p, site);
        if (modern)
            for (const auto& [key,value] : p.as_object())
                require(key == "mapId" || key == "mapRevision" || (site && key == "landmarkId") ||
                        (trial && (key == "budget" || key == "routeCode")), "未登记的活动参数 " + key);
        if (p.has("budget")) {
            double budget = p.number_or("budget", 0);
            require(trial && (budget == 400 || budget == 700), "计时预算只能是 400 或 700");
        }
        if (trial) {
            auto code = field(p, "routeCode");
            require(nonempty(code) && (world ? career_route_available(code,world->campus(),world->map_revision()) :
                code.starts_with("R1."+field(p,"mapId")+".f.") &&
                (code.ends_with(".forward.1") || code.ends_with(".reverse.1"))), "路线不可用 " + code);
        }
        if (node.has("next")) {
            require(!node.has("branches") && !node.has("fallback"), "固定后继与分支冲突");
            return next(node);
        }
        next(node, "fallback");
        inspect_rows(rows(node, "branches", 16, true), "分支", [&](const J& branch) {
            rules(branch, Site::Branch);
            auto status = field(branch, "status"), fact = field(branch, "fact");
            require(status == "completed" || status == "failed" || status == "cancelled", "结果状态无效");
            bool limit = branch.has("atMost"), equals = branch.has("equals");
            if (!branch.has("fact")) require(!limit && !equals, "缺少结果字段");
            else if (fact == "timeMs")
                require((trial || site) && !equals && branch.number_or("atMost", -1) >= 0, "计时条件无效");
            else require(!limit && nonempty(field(branch, "equals")) &&
                         ((site && fact == "landmarkId") || (action == "travel" && fact == "mapId")), "结果条件无效");
            next(branch);
        }, "");
    }

    void check_node(const J& node, const Ids& later) {
        auto type = field(node, "type");
        rules(node, Site::Node);
        presentation(node, type);
        if (type == "dialogue") {
            require(nonempty(field(node, "text")) && (!node.has("speaker") || nonempty(field(node, "speaker"))),
                    "对话内容无效");
            next(node);
        } else if (type == "choice") {
            if (modern && node.has("text")) require(nonempty(field(node, "text")), "选项提示无效");
            options(node, false);
        } else if (type == "activity") {
            activity(node);
        } else if (type == "end") {
            if (node.has("nextChapter")) require(later.contains(field(node, "nextChapter")), "后继章节无效 " + field(node, "nextChapter"));
            Ids rewards;
            inspect_rows(rows(node, "rewards", max_bytes), "奖励", [&](const J& reward) {
                rules(reward, Site::Other);
                add_id(rewards, reward);
                auto scope = field(reward, "scope");
                require(scope == "chapter" || scope == "attempt", "奖励范围无效");
            });
        } else throw std::runtime_error("未知节点类型 " + type);
    }

public:
    void validate(const J& story,bool archive) {
        archive_only=archive;
        const auto version = story.number_or("schemaVersion", 0);
        modern = version == 2 || version == 3;
        economy = version == 3 && story.has("economy");
        rules(story, Site::Book);
        require((modern || version == 1) && valid_id(field(story, "id")) && valid_id(field(story, "version"), true) &&
                ((!modern && !story.has("format")) || field(story, "format") == "forzero-story"), "剧情格式或版本无效");
        if (economy) story_economy::validate(story);
        if (!modern)
            for (const auto* key : {"requires", "contacts", "conversations", "schedule"})
                require(!story.has(key), "旧版剧情不支持手机应用");
        const Ids registered{"messages", "ride", "map", "schedule", "venues"};
        for (const auto& app : rows(story, "requires", registered.size()))
            require(app.is_string() && registered.contains(app.str_val) && apps.insert(app.str_val).second,
                    "未登记或重复的手机应用");
        for (const auto& person : rows(story, "contacts", 32)) {
            add_id(people, person);
            require(nonempty(field(person, "name")), "联系人无效");
        }
        for (const auto& thread : rows(story, "conversations", 32)) {
            need("messages");
            add_id(threads, thread);
            require(nonempty(field(thread, "title")) && people.contains(field(thread, "contact")), "会话或联系人无效");
        }
        for (const auto& event : rows(story, "schedule", 64)) {
            need("schedule");
            add_id(schedule, event);
            require(nonempty(field(event, "title")) && clock_time(field(event, "time")), "日程无效");
            place(event);
        }
        const auto& chapters = rows(story, "chapters", 16, true);
        Ids later, all;
        inspect_rows(chapters, "章节", [&](const J& chapter) { add_id(later, chapter); });
        inspect_rows(chapters, "章节", [&](const J& chapter) {
            rules(chapter, Site::Other);
            auto chapter_id = field(chapter, "id");
            later.erase(chapter_id);
            nodes.clear();
            const auto& list = rows(chapter, "nodes", 256 - all.size(), true);
            inspect_rows(list, "节点", [&](const J& node) {
                add_id(all, node);
                nodes.insert(field(node, "id"));
            });
            next(chapter, "entry");
            inspect_rows(list, "节点", [&](const J& node) { check_node(node, later); });
        });
    }
};
} // namespace

static JsonValue parse_story(const std::filesystem::path& path,bool archive) {
    std::ifstream input(path, std::ios::binary);
    require(input.good(), "无法打开剧情文件");
    string bytes(max_bytes + 1, '\0');
    input.read(bytes.data(), bytes.size());
    require(!input.bad() && input.gcount() <= static_cast<std::streamsize>(max_bytes), "剧情文件过大或读取失败");
    bytes.resize(static_cast<std::size_t>(input.gcount()));
    // The common JSON reader accepts literal line breaks in strings. A story
    // import must apply the same control character checks as JSON.parse.
    bool quoted = false, escaped = false;
    for (unsigned char c : bytes) {
        if (quoted) require(c >= 32, "剧情文本含有未转义的控制字符");
        if (!escaped && c == '"') quoted = !quoted;
        escaped = quoted && !escaped && c == '\\';
    }
    J story;
    try {
        story = parse_json(bytes);
    } catch (const std::runtime_error&) {
        throw std::runtime_error("剧情文件的 JSON 格式无效");
    }
    StoryValidator{}.validate(story,archive);
    return story;
}
JsonValue read_story(const std::filesystem::path& path) {return parse_story(path,false);}
void validate_archived_story(const std::filesystem::path& path) {parse_story(path,true);}
void install_story(const std::filesystem::path& path,const std::filesystem::path& root) {
    namespace fs=std::filesystem;
    const auto story=read_story(path);
    const auto& id=story.at("id").as_string();
    const auto& rev=story.at("version").as_string();
    const auto dir=root/"stories";
    fs::create_directories(dir);
    if(!fs::is_directory(fs::symlink_status(dir))) throw std::runtime_error("剧情目录不可用");
    for(const auto& e:fs::directory_iterator(dir)) {
        if(!fs::is_regular_file(e.symlink_status()) || e.path().extension()!=".json") continue;
        JsonValue old;
        try { old=read_story(e.path()); }
        catch(const std::exception&) { continue; } // Unrelated invalid manual drops remain untouched.
        if(old.at("id").as_string()!=id || old.at("version").as_string()!=rev) continue;
        if(to_json_string(old)==to_json_string(story)) return;
        throw std::runtime_error("已有同版本剧情，请更换版本号");
    }
    // Construct a single safe leaf from validated ids only.
    auto leaf=id+"!"+rev;
    for(char& c:leaf) if(c=='.') c='_';
    const auto target=dir/(leaf+".json");
    fs::copy_file(path,target,fs::copy_options::none);
}
} // namespace forzero
