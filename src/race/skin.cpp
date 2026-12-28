#include "race/skin.hpp"
#include "core/atomic_file.hpp"
#include "core/json.hpp"
#include "render/skin_geometry.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace forzero {
namespace fs = std::filesystem;
const JsonValue& skin_data() {
    static const JsonValue data = [] {
        static constexpr const char* chunks[] = {
#include "skin_data.inc"
        };
        std::string json;
        for (const char* s : chunks) json += s;
        return parse_json(json);
    }();
    return data;
}

namespace {
std::string load_text(const fs::path& file, std::size_t max_bytes = 131072) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() < 0) throw std::runtime_error("无法读取皮肤文件");
    if (std::size_t(in.tellg()) > max_bytes) throw std::runtime_error("皮肤文件超过大小限制");
    std::string data(std::size_t(in.tellg()), '\0');
    in.seekg(0);
    if (!in.read(data.data(), data.size())) throw std::runtime_error("皮肤文件读取不完整");
    return data;
}

void write_file(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    AtomicFile file(path);
    file.stream().write(text.data(), text.size());
    if (!file.commit()) throw std::runtime_error("无法写入皮肤文件");
}

#include "skin_edit.inl"

std::string summary(const RiderSkin& skin) {
    return std::string(skin.bike && skin.trail ? "自行车和摩托车" : skin.bike ? "仅自行车" :
                       skin.trail ? "仅摩托车" : "暂不适用当前车型")
        + "  " + std::to_string(skin.triangles) + " 面";
}
}

void SkinStudio::load(const fs::path& save_dir) {
    cancel();
    library_.clear();
    active_.reset();
    dir_ = save_dir / "skins";
    try {
        auto file = dir_ / "library.json";
        if (!fs::exists(file)) return;
        const auto root = parse_json(load_text(file, 32*1024*1024));
        for (const auto& item : root.at("models").as_array()) {
            auto skin = parse_skin(item.as_string());
            if (skin->id == root.string_or("active","")) active_ = skin;
            library_.push_back(std::move(skin));
        }
    } catch (const std::exception&) {
        message_ = "皮肤库读取失败，请检查存档中的 library.json";
        dir_.clear(); // never replace an unreadable collection
    }
}

void SkinStudio::inspect(std::string_view json) {
    confirm_ = {};
    try {
        auto proposed = parse_skin(json);
        if (pinned_) check_locks(*pinned_,*proposed,locked_);
        candidate_ = std::move(proposed);
        original_ = locking_ = false;
        trying_ = true;
        message_ = "正在试穿，应用后保存";
        for (const auto& saved : library_) if (saved->id == candidate_->id && saved->hash != candidate_->hash)
            message_ = "应用后将替换已有的" + saved->label;
    } catch (const std::exception& e) {
        message_ = e.what();
    }
}

void SkinStudio::import_file(const fs::path& path) {
    try { inspect(load_text(path)); }
    catch (const std::exception& e) { message_ = e.what(); }
}

void SkinStudio::rename(std::string_view label) {
    if (original_) { message_ = "请先返回新版"; return; }
    if (!preview()) { message_ = "请先选择自定义皮肤"; return; }
    try {
        auto spec = parse_json(preview()->json);
        const auto first = label.find_first_not_of(" \r\n\t");
        if (first == label.npos) throw std::runtime_error("名称不能为空");
        label = label.substr(first, label.find_last_not_of(" \r\n\t") - first + 1);
        int units = 0;
        for (unsigned char c : label) units += c >= 240 ? 2 : c < 128 || c >= 192;
        if (units > 32) throw std::runtime_error("名称最多 32 字");
        spec.set("label", JsonValue::make_string(std::string(label)));
        auto skin = parse_skin(to_json_string(spec));
        if (trying_) { candidate_ = skin; message_ = "应用后保存新名称"; }
        else save(skin);
    } catch (const std::exception& e) { message_ = e.what(); }
}

void SkinStudio::save(SkinPtr skin, bool remove) {
    if (dir_.empty()) throw std::runtime_error("无法修改皮肤库");
    auto next = library_;
    if (skin) std::erase_if(next,[&](const auto& s){return s->id == skin->id;});
    if (remove) skin = active_ && active_->id == skin->id ? nullptr : active_;
    else if (skin) next.push_back(skin);
    auto data = JsonValue::make_object();
    data.set("active", JsonValue::make_string(skin ? skin->id : "default"));
    auto models = JsonValue::make_array();
    for (const auto& item : next) models.arr_val.push_back(JsonValue::make_string(item->json));
    data.set("models",std::move(models));
    const auto text = to_json_string(data);
    if (text.size() > 32*1024*1024) throw std::runtime_error("皮肤库已满，请导出后清理旧款");
    write_file(dir_ / "library.json", text);
    library_ = std::move(next);
    active_ = skin;
    cancel();
    message_ = remove ? "已删除皮肤" : "已应用并保存";
}

fs::path SkinStudio::sheet_path(bool trail) const {
    const auto skin=preview();
    if (!skin || dir_.empty()) return {};
    return dir_/"exports"/("skin-"+skin->id+"-"+skin->hash+(trail?"-trail":"-bike")+"-views.png");
}
void SkinStudio::sheet_result(bool ok) {
    message_=ok?"六视图已保存到皮肤库的 exports 文件夹":"无法写入六视图，请检查存档目录";
}

SkinPtr SkinStudio::example() {
    // Illustrate an empty studio without changing the equipped model or
    // making the example available to export, apply or delete until tried.
    static const auto example = parse_skin(to_json_string(skin_data().at("example")));
    return example;
}

const RiderSkin* SkinStudio::display() const {
    if (auto skin = preview()) return skin.get();
    return example().get();
}

JourneyPage SkinStudio::page() const {
    auto skin = preview();
    JourneyPage p{"骑手皮肤", std::string(trying_ ? "试穿  " : "已穿戴  ") + (skin ? skin->label : "标准骑手"), message_};
    if (pinned_ && locking_) {
        p.title="锁定部件";
        p.subtitle="已锁定 "+std::to_string(locked_.size())+" 件";
        if(p.body.empty()) p.body="再次选择可以解锁。修订后导入的模型必须保留这些部件、关节和配色。";
        p.rows.push_back({"返回试穿","保留锁定范围","locks"});
        p.rows.push_back({"仅修改头部","锁定头部以外的部件","face"});
        p.rows.push_back({"仅修改身体","锁定头部","body"});
        p.rows.push_back({"清除全部锁定","","clear"});
        for(auto& part:pinned_->geometry->parts)
            p.rows.push_back({part.id,locked(locked_,part.id)?"已锁定":"可以修改","lock:"+part.id});
        return p;
    }
    if (trying_ && !original_) {
        p.rows.push_back({"应用并保存",summary(*skin),"apply"});
        p.rows.push_back({"取消试穿","恢复当前穿戴","cancel"});
    }
    if (skin) {
        static constexpr const char* views[]{"正面","左侧","右侧","背面","斜后方","脸部特写"};
        p.rows.push_back({"切换角度",angle_<0?"自动旋转":views[angle_],"angle"});
        p.rows.push_back({frozen_?"恢复动作":"定格动作",frozen_?"已定格":"固定姿势，方便对照细节","freeze"});
        p.rows.push_back({"导出六视图","五个全身角度和一张脸部特写","sheet"});
    }
    if(pinned_) {
        if(original_) p.subtitle="原稿  "+skin->label;
        p.rows.push_back({original_?"查看新版":"对照原稿","保留试穿中的修改","compare"});
        p.rows.push_back({"锁定部件","已锁定 "+std::to_string(locked_.size())+" 件","locks"});
        p.rows.push_back({"导出精修提示词","包含原稿和锁定范围","edit"});
        p.rows.push_back({"解除原稿保护","","release"});
        if(original_)return p;
    }
    p.rows.push_back({"试穿落日小熊猫","短外套和星形徽章","example"});
    p.rows.push_back({"标准骑手","恢复原厂装扮","default"});
    for (const auto& s : library_)
        p.rows.push_back({s->label,summary(*s),"wear:"+s->id});
    if (skin) {
        p.rows.push_back({"导出当前模型",skin->hash,"export"});
        if(!pinned_){
            p.rows.push_back({"保留原稿","精修时可锁定部件和对照改动","pin"});
            if(skin->version==1)p.rows.push_back({"升级副本","另存为 QSS 2，保留原模型","upgrade"});
        }
        p.rows.push_back({"从剪贴板改名","复制新名字后选择，最多 32 字","rename"});
        if (std::find(library_.begin(),library_.end(),skin)!=library_.end()) {
            bool pending = std::chrono::steady_clock::now() < confirm_;
            p.rows.push_back({pending ? "再次选择确认删除" : "删除这款皮肤",skin->label,"delete"});
        }
    }
    p.rows.push_back({"导出创作模板","中英文提示词和示例配方","template"});
    p.rows.push_back({"从文件试穿","骑手模型 JSON","import"});
    p.rows.push_back({"从剪贴板试穿","粘贴模型或配方","paste"});
    if (p.body.empty()) p.body = "选择模型先试穿，应用后保存。也可拖入文件或按 Ctrl+V。";
    return p;
}

void SkinStudio::select(std::string_view id) {
    latest_export_.clear();
    try {
        if (id != "delete") confirm_ = {};
        auto skin = preview();
        if (id=="angle" && skin) angle_=angle_==5?(frozen_?0:-1):angle_+1;
        else if (id=="freeze" && skin) {
            frozen_=!frozen_;
            if(frozen_ && angle_<0)angle_=0;
        } else if (id=="pin" && skin) {
            pinned_=skin; locked_.clear(); message_="已保留原稿，可锁定部件后导入新版";
        } else if (id=="release") {
            pinned_.reset(); locked_.clear(); original_=locking_=false; message_.clear();
        } else if (id=="compare" && pinned_) {
            original_=!original_; message_.clear();
        } else if (id=="locks" && pinned_) {
            locking_=!locking_; message_.clear();
        } else if (pinned_ && locking_ && (id=="body"||id=="face"||id=="clear")) {
            locked_.clear();
            for(auto& p:pinned_->geometry->parts){
                bool head=p.id=="head"||p.anchor=="head";
                if((id=="body"&&head)||(id=="face"&&!head))locked_.push_back(p.id);
            }
        } else if (pinned_ && locking_ && id.starts_with("lock:")) {
            const std::string key(id.substr(5));
            if(locked(locked_,key))std::erase(locked_,key);
            else locked_.push_back(key);
        } else if (id=="edit" && pinned_) {
            if(dir_.empty())throw std::runtime_error("无法访问皮肤文件夹");
            export_revision(dir_ / "exports",*pinned_,locked_);
            latest_export_=dir_/"exports"/("edit-"+pinned_->id+"-zh.txt");
            message_="已导出到存档目录下的 skins 文件夹中的 exports";
        } else if (id=="upgrade" && skin && skin->version==1) inspect(upgrade(*skin));
        else if (id=="example") inspect(to_json_string(skin_data().at("example")));
        else if (id=="cancel") cancel();
        else if (id=="apply" && trying_ && !original_) {
            if(pinned_) check_locks(*pinned_,*candidate_,locked_);
            save(candidate_);
        }
        else if (id=="default") save({});
        else if (id=="delete" && skin && std::find(library_.begin(),library_.end(),skin)!=library_.end()) {
            auto now = std::chrono::steady_clock::now();
            if (now < confirm_) save(skin,true);
            else { confirm_ = now + std::chrono::seconds(5); message_ = "五秒内再次选择删除即可确认"; }
        } else if (id=="template" || (id=="export" && skin)) {
            if (dir_.empty()) throw std::runtime_error("无法访问皮肤文件夹");
            auto out = dir_ / "exports";
            if (id=="template") {
                write_file(out / "example.json",to_json_string(skin_data().at("example")));
                std::string guide=to_json_string(skin_data().at("example"));
                for (const auto& [key,item] : skin_data().at("prompts").as_object()) {
                    write_file(out / (key+".txt"),item.as_string());
                    guide+="\n\n"+key+"\n"+item.as_string();
                }
                const auto file=out/"guide.txt";
                write_file(file,guide);
                latest_export_=file;
            } else {
                const auto file=out/("skin-"+skin->id+"-"+skin->hash+".json");
                write_file(file,skin->json);
                latest_export_=file;
            }
            message_ = "已导出到存档目录下的 skins 文件夹中的 exports";
        } else if (id.starts_with("wear:")) {
            for (auto& s : library_) if (s->id==id.substr(5)) {
                cancel(); candidate_ = s; trying_ = true; break;
            }
        }
    } catch (const std::exception& e) { message_ = e.what(); }
}
} // namespace forzero
