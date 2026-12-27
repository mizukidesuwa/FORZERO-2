#include "race/story_workshop.hpp"
#include "core/atomic_file.hpp"
#include "core/path_utf8.hpp"
#include "race/package_reader.hpp"
#include "race/story_debug.hpp"
#include "world/roadside.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace forzero {
namespace {
using J=JsonValue;
using career::Phase;
constexpr std::array phases={"info","pending","accepted","declined","expired"};
namespace fs=std::filesystem;
const J::Array& list(const J& j,const char* key) {
    static const J::Array empty;
    return j.has(key)?j.at(key).as_array():empty;
}
std::string val(const J& j,const char* key="id") { return j.string_or(key,""); }
J& prop(J& object,const std::string& key) {
    for (auto& p:object.obj_val) if (p.first==key) return p.second;
    throw std::runtime_error("Missing story progress field");
}
const J& item(const J& j,const char* key,const std::string& id) {
    for (const auto& i:list(j,key)) if (val(i)==id) return i;
    throw std::runtime_error("Unknown story record");
}
const RoadsideLandmark* place(const J& p) {
    for (const auto& site:roadside_landmarks(val(p,"mapId"),val(p,"mapRevision")))
        if (site.id==val(p,"landmarkId")) return &site;
    return nullptr;
}
std::string label(const J& p) {
    const auto* site=place(p);
    return site?std::string(site->name):val(p,"mapId");
}
// Option ids are local to a single question. Preserve existing command ids
// when unambiguous and bind reused ids to their source message or node.
std::string option_command(const J& book,const J& owner,const J& option,bool reply) {
    const auto key=val(option,"optionId");
    const std::string prefix=reply?"reply:":"choice:";
    auto collision=[&](const J& source) {
        if (&source==&owner) return false;
        for (const auto& other:list(source,"options")) if (val(other,"optionId")==key) return true;
        return false;
    };
    for (const auto& chapter:list(book,"chapters")) for (const auto& node:list(chapter,"nodes")) {
        if (reply) {
            for (const auto& note:list(node,"notifications"))
                if (collision(note)) return prefix+val(owner)+":"+key;
        } else if (val(node,"type")=="choice" && collision(node)) return prefix+val(owner)+":"+key;
    }
    return prefix+key;
}

// Saved state may only contain assignments the installed revision can make.
void validate_facts(const J& book,const career::Facts& facts) {
    if (facts.empty()) return;
    std::set<std::string> found;
    auto check=[&](const J& source) {
        for (const auto& [key,value]:story_facts(source,"setFacts")) {
            auto it=facts.find(key);
            if (it!=facts.end() && it->second==value) found.insert(key);
        }
    };
    for (const auto& chapter:list(book,"chapters")) for (const auto& node:list(chapter,"nodes")) {
        check(node);
        if (val(node,"type")=="choice") for (const auto& option:list(node,"options")) check(option);
        if (val(node,"type")=="activity") for (const auto& branch:list(node,"branches")) check(branch);
        for (const auto& note:list(node,"notifications")) {
            check(note);
            for (const auto& option:list(note,"options")) check(option);
        }
    }
    if (found.size()!=facts.size()) throw std::runtime_error("Unknown saved story fact");
}
}

void StoryWorkshop::browse(const std::string& root) {
    pause();
    root_=fs::path(root)/"stories";
    screen_=Library;
    works_.clear();
    notice_.clear();
    try {
        fs::create_directories(root_);
        for (const auto& entry:fs::directory_iterator(root_)) {
            if (entry.is_regular_file() && !entry.is_symlink() && entry.path().extension()==".json")
                works_.push_back(entry.path());
        }
        std::sort(works_.begin(),works_.end());
    } catch (...) { notice_="无法打开剧情目录"; }
}
void StoryWorkshop::preview_file(const std::string& name) {
    for (size_t i=0;i<works_.size();++i) {
        if(path_utf8(works_[i].filename())==name) {
            choose("file:"+std::to_string(i));
            return;
        }
    }
    notice_="此作品已更改，请刷新列表";
}

const J& StoryWorkshop::current() const {
    return item(item(book_,"chapters",val(state_,"chapter")),"nodes",val(state_,"node"));
}
const J& StoryWorkshop::notification(const std::string& id,std::string_view chapter) const {
    for (const auto& c:list(book_,"chapters")) {
        if (!chapter.empty() && chapter!=val(c)) continue;
        for (const auto& n:list(c,"nodes")) {
            if (id=="node:"+val(n) && val(n,"presentation")=="phone") return n;
            for (const auto& m:list(n,"notifications")) if (val(m)==id) return m;
        }
    }
    throw std::runtime_error("Missing story message");
}

void StoryWorkshop::schedule(const J& note,double at) {
    const double lifetime=note.number_or("expiresAfter",0);
    career::Event event{val(note),at,lifetime?at+lifetime:0,
        note.has("options")?Phase::Pending:Phase::Info,false,{},val(state_,"chapter")};
    timeline_.schedule(std::move(event),story_facts(note,"when"),story_facts(note,"setFacts"));
}

void StoryWorkshop::restore(const std::string& key) {
    auto require=[](bool ok){ if (!ok) throw std::runtime_error("Invalid story journal"); };
    state_=parse_json_file(save_.string());
    require(val(state_,"key")==key && state_.at("receipts").is_object() && state_.at("choices").is_object());
    story_economy::restore(book_,state_);
    const auto& node=current();
    if (state_.has("count")) {
        const auto count=state_.at("count").as_int();
        require(count>=0 && count<2147483647);
    }
    if (state_.has("clock")) timeline_.advance(state_.at("clock").as_number());
    timeline_.apply(story_facts(state_,"facts"));
    validate_facts(book_,timeline_.facts());
    const auto chapter=val(state_,"chapter");
    const bool ended=val(node,"type")=="end";
    for (const auto& row:state_.at("mail").as_array()) {
        career::Event event;
        event.id=val(row);
        event.scope=row.at("chapter").as_string();
        require(!event.scope.empty());
        const auto& note=notification(event.id,event.scope);
        const bool phone=event.id.starts_with("node:");
        const auto status=val(row,"status");
        auto phase=std::find(phases.begin(),phases.end(),status);
        require(phase!=phases.end());
        event.status=static_cast<Phase>(phase-phases.begin());
        require((event.status!=Phase::Info)==(phone || note.has("options")));
        if (row.has("read")) event.read=row.at("read").as_bool();
        if (row.has("reply")) event.reply=row.at("reply").as_string();
        const bool responded=event.status==Phase::Accepted || event.status==Phase::Declined;
        if (responded && note.has("options")) {
            const auto& options=list(note,"options");
            require(std::any_of(options.begin(),options.end(),[&](const J& o) {
                return val(o,"text")==event.reply && (event.status==Phase::Declined)==(!phone && o.bool_or("decline",false));
            }));
        } else require(event.reply.empty() && event.status!=Phase::Declined);
        // Old journals persisted the deadline but omitted the delivery time.
        require(row.has("until")==note.has("expiresAfter"));
        if (row.has("until")) event.expires=row.at("until").as_number();
        const auto lifetime=note.number_or("expiresAfter",0);
        event.at=row.has("at")?row.at("at").as_number():std::max(0.,event.expires-lifetime);
        require(event.at<=timeline_.now()+1e-8 && (!lifetime || std::abs(event.at+lifetime-event.expires)<1e-8));
        if (ended || event.scope!=chapter || (phone && event.id!="node:"+val(node))) event.expire();
        timeline_.restore(std::move(event));
    }
    if (val(node,"presentation")=="phone") {
        const auto* record=timeline_.find("node:"+val(node));
        require(record && record->pending());
    }
    for (const auto& row:list(state_,"waiting")) {
        const auto id=val(row);
        const auto& note=notification(id,chapter);
        const double at=row.at("at").as_number();
        require(!ended && !id.starts_with("node:") && !timeline_.known(id) && at>timeline_.now() &&
                at<=timeline_.now()+note.number_or("afterSeconds",0));
        schedule(note,at);
    }
    std::erase_if(state_.obj_val,[](const auto& field){
        return field.first=="mail" || field.first=="clock" || field.first=="facts" || field.first=="waiting";
    });
}

bool StoryWorkshop::save() {
    if (!playing() || sandbox_) return true;
    try {
        auto journal=state_;
        journal.set("clock",J::make_number(timeline_.now()));
        J mail=J::make_array(), waiting=J::make_array(), facts=J::make_object();
        for (const auto& e:timeline_.entries()) {
            auto row=J::make_object({{"id",J::make_string(e.id)},{"chapter",J::make_string(e.scope)},
                {"status",J::make_string(phases.at(static_cast<size_t>(e.status)))},{"at",J::make_number(e.at)}});
            if (e.expires) row.set("until",J::make_number(e.expires));
            if (e.read) row.set("read",J::make_bool(true));
            if (!e.reply.empty()) row.set("reply",J::make_string(e.reply));
            mail.arr_val.push_back(std::move(row));
        }
        for (const auto& q:timeline_.waiting())
            waiting.arr_val.push_back(J::make_object({{"id",J::make_string(q.event.id)},{"at",J::make_number(q.event.at)}}));
        for (const auto& [key,value]:timeline_.facts()) facts.set(key,J::make_string(value));
        journal.set("mail",std::move(mail));
        journal.set("waiting",std::move(waiting));
        journal.set("facts",std::move(facts));
        auto bytes=to_json_string(journal);
        if(bytes.size()>2097152) throw std::runtime_error("Story progress too large");
        std::optional<Checkpoint> next;
        if (economy() || trial_) next.emplace(state_,timeline_);
        fs::create_directories(save_.parent_path());
        AtomicFile file(save_);
        file.stream()<<bytes;
        if (!file.commit()) throw std::runtime_error("Story write failed");
        committed_=std::move(next);
        return true;
    } catch (...) {
        notice_="进度未能保存，请检查存档目录。";
        if (committed_) {
            state_=committed_->state;
            timeline_=committed_->timeline;
            notice_+=" 已恢复上次保存的进度。";
        }
        return false;
    }
}
void StoryWorkshop::pause() {
    save();
    task_.clear();
    screen_=Library;
    timeline_={};
    state_=J{};
    committed_.reset();
    sandbox_=false;
}
void StoryWorkshop::begin(const std::string& key,const std::string& node) {
    timeline_={};
    state_=J::make_object({{"key",J::make_string(key)},
        {"choices",J::make_object()},{"receipts",J::make_object()}});
    story_economy::init(book_,state_);
    enter(node);
}
void StoryWorkshop::enter(std::string node) {
    for (const auto& chapter:list(book_,"chapters")) for (const auto& n:list(chapter,"nodes")) {
        if (val(n)!=node) continue;
        state_.set("chapter",J::make_string(val(chapter)));
        state_.set("node",J::make_string(node));
        if (!story_economy::apply(book_,state_,n)) throw std::runtime_error("Invalid story income");
        timeline_.expire_if([](const career::Event& e){return e.id.starts_with("node:");});
        timeline_.apply(story_facts(n,"setFacts"));
        for (const auto& note:list(n,"notifications"))
            schedule(note,timeline_.now()+note.number_or("afterSeconds",0));
        if (val(n,"presentation")=="phone") {
            const auto key="node:"+node;
            timeline_.forget(key);
            timeline_.schedule({key,timeline_.now(),0,Phase::Pending,false,{},val(chapter)});
        }
        if (val(n,"type")=="end") {
            timeline_.close_scope(val(chapter));
            const auto last=val(state_,"last");
            for (const auto& reward:list(n,"rewards")) {
                bool attempt=val(reward,"scope")=="attempt";
                if (attempt && last.empty()) continue;
                prop(state_,"receipts").set(val(chapter)+":"+val(reward)+":"+(attempt?last:""),J::make_bool(true));
            }
            if (n.has("nextChapter")) enter(val(item(book_,"chapters",val(n,"nextChapter")),"entry"));
        }
        return;
    }
    throw std::runtime_error("Invalid story successor");
}
int StoryWorkshop::unread() const {
    return playing()?timeline_.unread():0;
}

JourneyPage StoryWorkshop::page() const {
    JourneyPage p{"剧情工坊","本地作品",notice_};
    auto row=[&](std::string text,std::string id,std::string detail="") {
        p.rows.push_back({std::move(text),std::move(detail),std::move(id)});
    };
    if (screen_==Library) {
        p.phone.app=HandsetContent::Workshop;
        if (p.body.empty()) p.body="选择作品进入故事。试演和正式游玩分别保存进度。";
        for (int i=0;i<int(works_.size());++i) {
            row(path_utf8(works_[i].stem()),"file:"+std::to_string(i));
        }
        row("骑行社的早晨","starter","内置短篇");
        row("从文件安装剧情","install","JSON");
        return p;
    }
    p.subtitle=val(book_)+"    "+val(book_,"version");
    if (screen_==Modes) {
        p.phone.app=HandsetContent::Workshop;
        if (p.body.empty()) p.body="作品校验通过";
        row("正式游玩","play","继续这个修订的进度");
        row("试演","trial","单独记录选择与奖励");
        return p;
    }
    if (screen_==Debug && trial_ && !running()) return story_debug_page(book_,state_,timeline_,debug_tab_,notice_);
    if (screen_==Shop || screen_==Ledger) {
        auto shop=story_economy::page(book_,state_,screen_==Ledger);
        if (!notice_.empty()) shop.body=notice_+"\n"+shop.body;
        if (sandbox_) shop.subtitle+="  临时调试";
        return shop;
    }
    p.subtitle+=(sandbox_?"    临时调试":trial_?"    试演":"    正式游玩");
    auto choice=[&](const J& owner,const J& o,bool reply){
        row(val(o,"text"),option_command(book_,owner,o,reply),story_economy::detail(book_,state_,o));
        p.rows.back().enabled=story_economy::allowed(book_,state_,o);
    };
    auto append=[&](const std::string& text){ if (!p.body.empty()) p.body+="\n"; p.body+=text; };
    auto thread=[&](const J& m){return val(item(book_,"conversations",val(m,"conversation")),"title");};
    auto location=[&](const J& message) {
        if (message.has("place")) row("查看地点","place",label(message.at("place")));
    };
    if (screen_==Inbox) {
        p.title="消息";
        p.phone.app=HandsetContent::Inbox;
        for (const auto& m:timeline_.entries()) {
            const auto& note=notification(m.id);
            row(thread(note),"mail:"+m.id,val(note,"text"));
            p.rows.back().badge=m.read?0:1;
        }
    } else if (screen_==Letter) {
        const auto& m=notification(letter_);
        const auto& record=*timeline_.find(letter_);
        p.title=thread(m);
        p.format=JourneyPage::Message;
        append(val(m,"text"));
        p.phone.app=HandsetContent::Chat;
        p.phone.bubbles.push_back({p.body});
        if (m.has("place")) append(label(m.at("place")));
        if (record.pending()) {
            if (letter_.starts_with("node:") && val(m,"type")=="dialogue") row("继续","next");
            for (const auto& o:list(m,"options")) {
                if ((running() && !o.bool_or("stay",false)) || !timeline_.matches(story_facts(o,"when"))) continue;
                choice(m,o,!letter_.starts_with("node:"));
            }
        } else if (record.status==Phase::Expired) {
            append("邀约已过期");
            p.phone.bubbles.front().stamp="邀约已过期";
        } else if (!record.reply.empty()) {
            append("你回复了“"+record.reply+"”");
            p.phone.bubbles.push_back({record.reply,{},true});
        }
        location(m);
    } else if (screen_==Schedule) {
        p.title="日程";
        p.phone.app=HandsetContent::Schedule;
        for (const auto& e:list(book_,"schedule")) {
            append(val(e,"time")+"  "+val(e,"title")+"　"+label(e.at("place")));
            row("查看"+label(e.at("place")),"place:"+val(e),val(e,"time")+"  "+val(e,"title"));
        }
    } else {
        const auto& n=current();
        const auto format=val(n,"presentation");
        if (format=="phone") {
            p.title=thread(n);
            p.phone.app=HandsetContent::Chat;
            p.format=JourneyPage::Message;
        } else {
            p.title=n.string_or("speaker","剧情工坊");
            if (format=="dialogue") p.format=JourneyPage::Dialogue;
        }
        if (n.has("text")) append(val(n,"text"));
        if (n.has("place")) append(label(n.at("place")));
        if (val(n,"type")=="end") {
            append("故事已结束，已获得 "+std::to_string(state_.at("receipts").obj_val.size())+" 项奖励。");
        } else if (val(n,"type")=="choice") {
            for (const auto& o:list(n,"options")) if (timeline_.matches(story_facts(o,"when")))
                choice(n,o,false);
        } else if (val(n,"type")=="dialogue") row("继续","next");
        else {
            const auto a=val(n,"action");
            const auto& args=n.at("parameters");
            append(label(args));
            if (args.has("budget")) append("装车预算 "+std::to_string(args.at("budget").as_int())+" 元");
            if (running()) { row("继续骑行","ride"); row("放弃这次任务","cancel"); }
            else {
                row(a=="travel"?"前往地图":a=="visit"?"骑到目的地":a=="courier"?"开始定点闪送":"开始计时","start");
                if (a!="travel" && needs_vehicle()) {
                    p.rows.back().enabled=false;
                    p.rows.back().detail="请先在作品车库选用车辆";
                }
            }
        }
        location(n);
        if (!timeline_.entries().empty()) row("消息","inbox",std::to_string(unread())+" 条未读");
        if (!list(book_,"schedule").empty()) row("日程","schedule");
        if (!running() && economy()) {
            row("作品车库","shop","余额 "+std::to_string(story_economy::balance(state_))+" 元");
            if (equipment()) row("骑上作品车辆","ride");
        }
        if (trial_ && !running()) row("作者调试","debug");
        if (sandbox_) { if (!running()) row("回到原试演","resume-trial"); }
        else row("保存后离开","exit");
    }
    return p;
}

std::string StoryWorkshop::choose(const std::string& id) {
    notice_.clear();
    try {
        if (screen_==Library && (id=="starter" || id.starts_with("file:"))) {
            book_=read_story(id=="starter"?fs::path("tools/story/example.json"):works_.at(std::stoul(id.substr(5))));
            screen_=Modes;
        } else if (screen_==Modes && (id=="play" || id=="trial")) {
            trial_=id=="trial";
            sandbox_=false;
            committed_.reset();
            const std::string key=val(book_)+"!"+val(book_,"version")+(trial_?"!trial":"!play");
            save_=root_/"progress"/(key+".json");
            timeline_={};
            if (fs::exists(save_)) {
                if (fs::file_size(save_)>2097152) throw std::runtime_error("Story progress too large");
                restore(key);
            } else {
                begin(key,val(list(book_,"chapters").front(),"entry"));
            }
            screen_=Read;
            if (!save() && (economy() || trial_)) {state_=J{};screen_=Modes;}
        } else if (playing()) {
            // A click may arrive after expiry, a change of scene or a newly delivered effect.
            const auto visible=page();
            if (std::none_of(visible.rows.begin(),visible.rows.end(),
                [&](const JourneyRow& row){return row.enabled && row.id==id;})) return "";
            if (id=="exit") {
                if (!save()) return "";
                state_=J{};
                pause();
                return "close";
            }
            if (id=="shop") {screen_=Shop;return "";}
            if (screen_==Shop) {
                if (id=="ledger") screen_=Ledger;
                else if (story_economy::choose(book_,state_,id)) save();
                return "";
            }
            if (trial_ && !running()) {
                if (id=="debug" || id.starts_with("debug:")) {
                    debug_tab_=id=="debug"?"":id.substr(6);
                    screen_=Debug;
                    return "";
                }
                if (screen_==Debug && id.starts_with("retry:") && committed_) {
                    sandbox_=true;
                    begin(val(state_,"key"),id.substr(6));
                    screen_=Read;
                    return "";
                }
                if (id=="resume-trial" && committed_) {
                    sandbox_=false;
                    state_=committed_->state;
                    timeline_=committed_->timeline;
                    screen_=Read;
                    return "";
                }
            }
            if (id=="ride") return "close";
            if (id=="start") return "start";
            if (id=="cancel") { settle("cancelled"); return ""; }
            if (id=="inbox") screen_=Inbox;
            else if (id=="schedule") screen_=Schedule;
            else if (id.starts_with("mail:")) {
                letter_=id.substr(5);
                const auto thread=val(notification(letter_),"conversation");
                timeline_.mark_read([&](const career::Event& e){return val(notification(e.id),"conversation")==thread;});
                screen_=Letter;
            } else if (id=="next") {
                const auto& n=current();
                if (val(n,"presentation")=="phone") {
                    auto* event=timeline_.find("node:"+val(n));
                    if (!event || !event->pending()) return "";
                    event->status=Phase::Accepted;
                    event->read=true;
                }
                enter(val(n,"next"));
                screen_=Read;
            } else if (id.starts_with("choice:") || id.starts_with("reply:")) {
                const bool reply=id.starts_with("reply:");
                const auto& n=reply?notification(letter_):current();
                const auto option=id.substr(id.rfind(':')+1);
                for (auto& o:list(n,"options")) if (val(o,"optionId")==option) {
                    if (reply || val(n,"presentation")=="phone") {
                        const auto key=reply?letter_:"node:"+val(n);
                        if (!timeline_.respond(key,val(o,"text"),reply && o.bool_or("decline",false))) return "";
                    }
                    prop(state_,"choices").set(reply?"mail:"+letter_:val(n),J::make_string(option));
                    if (!story_economy::apply(book_,state_,o)) throw std::runtime_error("Invalid story payment");
                    timeline_.apply(story_facts(o,"setFacts"));
                    if (!o.bool_or("stay",false)) enter(val(o,"next"));
                    screen_=Read;
                    break;
                }
            }
            save();
        }
    } catch (const std::exception& e) {
        state_=J{};
        task_.clear();
        notice_=screen_==Library?e.what():"无法读取进度，已保留原文件。";
        committed_.reset();
        sandbox_=false;
        screen_=Library;
    }
    return "";
}
bool StoryWorkshop::back() {
    if (screen_==Library || screen_==Read) return false;
    if (screen_==Debug && !debug_tab_.empty()) debug_tab_.clear();
    else screen_=screen_==Modes?Library:screen_==Letter?Inbox:screen_==Ledger?Shop:Read;
    notice_.clear();
    return true;
}

const J& StoryWorkshop::parameters() const { return current().at("parameters"); }
bool StoryWorkshop::needs_vehicle() const {
    if (!economy() || equipment()) return false;
    const auto* vehicles=book_.at("economy").find("vehicles");
    return vehicles && !vehicles->as_object().empty();
}
void StoryWorkshop::start() {
    if (!playing() || running() || val(current(),"type")!="activity") return;
    if (val(current(),"action")!="travel" && needs_vehicle()) return;
    task_=val(current(),"action");
    arrival_.reset();
    elapsed_=saved_=0;
    const auto count=state_.number_or("count",0)+1;
    state_.set("count",J::make_number(count));
    if (!save() && economy()) task_.clear();
}
std::optional<StoryWorkshop::Visit> StoryWorkshop::restore_visit(const std::function<bool(Vec3)>& safe) {
    const auto* row=state_.find("visit");
    if (task_!="visit" || !row || !row->is_object() || val(*row,"node")!=val(current()))return {};
    for(const char* key:{"x","y","z","heading","elapsed"})
        if(!row->has(key) || !row->at(key).is_number() || !std::isfinite(row->at(key).as_number()))return {};
    Visit v{{row->at("x").as_number(),row->at("y").as_number(),row->at("z").as_number()},
             row->at("heading").as_number(),row->at("elapsed").as_number()};
    if(v.elapsed<0 || std::abs(v.pos.y)>5000 || !safe(v.pos))return {};
    elapsed_=saved_=v.elapsed;
    return v;
}
std::string StoryWorkshop::map() const { return val(parameters(),"mapId"); }
std::optional<Vec3> StoryWorkshop::preview(std::string_view id,std::string_view campus,std::string_view revision) const {
    if (!playing()) return {};
    const J* row=nullptr;
    if (screen_==Schedule && id.starts_with("place:")) {
        for(const auto& e:list(book_,"schedule")) if(val(e)==id.substr(6)) row=&e;
    } else if (id=="place" && screen_==Letter) row=&notification(letter_);
    else if (id=="place" && screen_==Read) row=&current();
    if(!row || !row->has("place"))return {};
    const auto& address=row->at("place");
    if(val(address,"mapId")!=campus || val(address,"mapRevision")!=revision)return {};
    if(auto site=place(address))return Vec3{site->x,site->y,site->z};
    return {};
}
std::optional<Vec3> StoryWorkshop::target() const {
    if (task_!="visit") return {};
    if (auto site=place(parameters())) return Vec3{site->x,site->y,site->z};
    return {};
}
std::string StoryWorkshop::hint() const {
    if (task_=="visit") return "骑到"+label(parameters())+"附近并停稳";
    if (playing() && current().has("status")) {
        const auto status=val(current(),"status");
        const auto& e=item(book_,"schedule",status);
        return val(e,"time")+"    "+val(e,"title")+"    "+label(e.at("place"));
    }
    return {};
}
bool StoryWorkshop::step(double dt,Vec3 pos,double speed,double heading) {
    if (!playing()) return false;
    if (timeline_.tick(dt)) save();
    if (!running()) return false;
    elapsed_+=dt;
    if (auto point=target()) {
        const bool inside=std::hypot(pos.x-point->x,pos.y-point->y,pos.z-point->z)<=10;
        if (arrival_.observe(task_,inside,speed,dt)) return settle("completed",std::round(elapsed_*1000));
        state_.set("visit",J::make_object({{"node",current().at("id")},{"x",J::make_number(pos.x)},
            {"y",J::make_number(pos.y)},{"z",J::make_number(pos.z)},{"heading",J::make_number(heading)},
            {"elapsed",J::make_number(elapsed_)}}));
        if (elapsed_-saved_>=4) { save(); saved_=elapsed_; }
    }
    return false;
}
bool StoryWorkshop::settle(const std::string& status,double ms) {
    if (!running()) return false;
    const auto& n=current();
    auto next=val(n,"next");
    if (next.empty()) {
        next=val(n,"fallback");
        for (const auto& b:list(n,"branches")) {
            if (val(b,"status")!=status || !timeline_.matches(story_facts(b,"when")) ||
                !story_economy::allowed(book_,state_,b)) continue;
            auto fact=val(b,"fact");
            if (fact.empty() || (status=="completed" && (fact=="timeMs" ? ms<=b.at("atMost").as_number()
                    : val(parameters(),fact.c_str())==val(b,"equals")))) {
                if (!story_economy::apply(book_,state_,b)) continue;
                timeline_.apply(story_facts(b,"setFacts"));
                next=val(b,"next");
                break;
            }
        }
    }
    if (task_=="visit") state_.set("visit",J{});
    state_.set("last",J::make_string(std::to_string(state_.at("count").as_int())));
    state_.set("result",J::make_string(status));
    state_.set("timeMs",J::make_number(ms));
    task_.clear();
    enter(next);
    screen_=Read;
    save();
    return true;
}
}
