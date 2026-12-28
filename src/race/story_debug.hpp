#pragma once

#include "race/package_reader.hpp"
#include "race/story_economy.hpp"

namespace forzero {

// A read-only view of the active trial. StoryWorkshop checks the displayed
// command before starting a separate, unsaved run at the selected node.
inline JourneyPage story_debug_page(const JsonValue& book, const JsonValue& state,
                                    const career::Timeline& timeline, std::string_view tab,
                                    const std::string& notice = {}) {
    using J = JsonValue;
    using std::string;
    using std::to_string;
    const auto& chapters = book.at("chapters").as_array();
    const auto& here = state.at("chapter").as_string();
    const auto& current = state.at("node").as_string();
    const bool economy = story_economy::enabled(book);
    const auto& facts = timeline.facts();
    const auto& receipts = state.at("receipts").as_object();
    JourneyPage page{"作者调试", here + "    " + current, notice};
    page.format=JourneyPage::StoryLibrary;
    auto text = [&](const string& line) {
        if (!page.body.empty()) page.body += "\n";
        page.body += line;
    };
    auto link = [&](string title, string action, string detail = {}) {
        page.rows.push_back({std::move(title),std::move(detail),std::move(action)});
    };
    auto rows = [](const J& source, const char* key) -> const J::Array& {
        static const J::Array empty;
        return source.has(key) ? source.at(key).as_array() : empty;
    };
    if (tab.empty()) {
        text("分段重试会从初始资产、空变量开始，进入节点时执行该节点的效果。不会覆盖原试演和正式进度。");
        link("查看变量","debug:facts",to_string(facts.size()) + " 项");
        link("检查条件","debug:conditions",current);
        link("查看奖励","debug:rewards",to_string(receipts.size()) + " 项");
        if (economy) link("查看收支","debug:ledger","余额 " + to_string(story_economy::balance(state)) + " 元");
        link("重试当前节点","retry:" + current,current);
        link("选择章节和节点","debug:chapters",to_string(chapters.size()) + " 章");
        return page;
    }
    if (tab == "facts") {
        page.title = "试演变量";
        if (facts.empty()) text("尚未设置变量。");
        for (const auto& [key,value] : facts) text(key + " = " + value);
    } else if (tab == "rewards") {
        page.title = "已获奖励";
        if (receipts.empty()) text("尚未获得奖励。");
        for (const auto& receipt : receipts) {
            const auto& key = receipt.first;
            const auto a = key.find(':'), b = key.find(':',a+1);
            text(key.substr(0,a) + "  " + key.substr(a+1,b-a-1) +
                 (b+1 < key.size() ? "  尝试 " + key.substr(b+1) : "  章节奖励"));
        }
    } else if (tab == "ledger" && economy) {
        page = story_economy::page(book,state,true);
        if (!notice.empty()) text(notice);
    } else if (tab == "chapters") {
        page.title = "选择章节";
        for (const auto& chapter : chapters) {
            const auto& id = chapter.at("id").as_string();
            link(id,"debug:chapter:" + id,to_string(chapter.at("nodes").arr_val.size()) + " 个节点");
        }
    } else if (tab.starts_with("chapter:")) {
        page.title = "分段重试";
        text("从初始资产和空变量开始，不保存本次重试。");
        for (const auto& chapter : chapters) if (chapter.at("id").as_string() == tab.substr(8)) {
            page.subtitle = chapter.at("id").as_string();
            const auto& entry = chapter.at("entry").as_string();
            link("重试整章","retry:" + entry,entry);
            for (const auto& node : chapter.at("nodes").as_array()) {
                const auto& id = node.at("id").as_string();
                if (id != entry) link(id,"retry:" + id,node.string_or("text",node.string_or("type","")));
            }
        }
        link("返回章节列表","debug:chapters");
    } else if (tab == "conditions") {
        page.title = "条件检查";
        if (economy) text("当前余额 " + to_string(story_economy::balance(state)) + " 元");
        bool any = false;
        auto inspect = [&](const J& option, const string& label, bool is_notice = false) {
            any = true;
            const auto when = story_facts(option,"when");
            const bool ok = timeline.matches(when) && (is_notice || story_economy::allowed(book,state,option));
            text(label + (ok ? "  条件满足" : "  未满足"));
            for (const auto& [name,expected] : when) {
                auto found = facts.find(name);
                if (found == facts.end() || found->second != expected)
                    text(name + " 需要 " + expected + "，当前" +
                         (found == facts.end() ? "未设置" : "为 " + found->second));
            }
            if (!is_notice) {
                const auto amount = story_economy::detail(book,state,option);
                if (!amount.empty()) text(amount);
            }
        };
        for (const auto& chapter : chapters) if (chapter.at("id").as_string() == here) {
            for (const auto& node : chapter.at("nodes").as_array()) {
                const bool active = node.at("id").as_string() == current;
                if (active && node.string_or("type","") == "choice")
                    for (const auto& o : rows(node,"options")) inspect(o,"选项 " + o.at("optionId").as_string());
                if (active && node.string_or("type","") == "activity") {
                    int index = 0;
                    for (const auto& branch : rows(node,"branches")) {
                        text("分支 " + to_string(++index) + "  等待结果 " + branch.at("status").as_string());
                        if (branch.has("fact"))
                            text(branch.at("fact").as_string() + (branch.has("equals") ?
                                " = " + branch.at("equals").as_string() : " ≤ " + to_json_string(branch.at("atMost"))));
                        inspect(branch,"变量和余额");
                    }
                }
                for (const auto& note : rows(node,"notifications")) {
                    const auto& id = note.at("id").as_string();
                    const auto* event = timeline.find(id);
                    if (!event && (active || timeline.known(id))) inspect(note,"通知 " + id + " 的变量",true);
                    if (event && event->pending())
                        for (const auto& reply : rows(note,"options"))
                            inspect(reply,"回复 " + id + "  " + reply.at("optionId").as_string());
                }
            }
        }
        if (!any) text("当前没有待检查的选项、分支或通知。");
    }
    link("返回调试首页","debug:");
    return page;
}
} // namespace forzero
