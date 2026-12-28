#include "race/profile_archive.hpp"
#include "core/atomic_file.hpp"
#include "core/path_utf8.hpp"
#include "race/ride_journal.hpp"
#include "world/map_library.hpp"

#include "core/json.hpp"
#include "core/sound_slots.hpp"
#include "race/activities.hpp"
#include "race/package_reader.hpp"
#include "race/phone.hpp"
#include "race/playback.hpp"
#include "race/player_profile.hpp"
#include "race/time_trial.hpp"
#include "world/scenery.hpp"

#include <miniz.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#include <thread>
#endif

namespace forzero {
namespace {
namespace fs=std::filesystem;
using std::string;
using std::string_view;
using J=JsonValue;
constexpr std::size_t max_entries=32768;
constexpr std::uint64_t MiB=1024*1024;
constexpr string_view marker="forzero-backup.json";
constexpr std::array folders{"","routes","records","playback","scenes","skins","challenges",
                             "stories","stories/progress","audio","audio/bike","audio/trail"};

void require(bool condition,const char* message) {
    if(!condition) throw std::runtime_error(message);
}

bool plain_file(const fs::path& p) {
    const auto type=fs::symlink_status(p);
    return fs::is_regular_file(type);
}
bool plain_folder(const fs::path& p) { return fs::is_directory(fs::symlink_status(p)); }

bool valid_id(string_view id) {
    return id.size()>=13 && id.size()<=16 && id.find_first_not_of("0123456789")==id.npos;
}
string label(const string& id) {
    if(id.empty()) return "原始档案";
    const auto epoch=std::chrono::sys_time<std::chrono::microseconds>{std::chrono::microseconds(std::stoll(id))};
    auto seconds=std::chrono::system_clock::to_time_t(std::chrono::time_point_cast<std::chrono::system_clock::duration>(epoch));
    char date[32]{};
    std::tm local{};
#ifdef _WIN32
    if(localtime_s(&local,&seconds)==0)
#else
    if(localtime_r(&seconds,&local))
#endif
        if(std::strftime(date,sizeof(date),"%m-%d %H:%M:%S",&local)) return string(date)+"."+id.substr(id.size()-6,3);
    return "档案 "+id.substr(id.size()-6);
}

// Accept only single data files from known folders. No archives inside
// archives, directory entries, executables, temporary files or exports.
std::uint64_t limit(string_view name) {
    if(name.empty() || name.size()>240 || name.find("..")!=name.npos ||
       name.find_first_of("\\:*?\"<>|")!=name.npos) return 0;
    const auto slash=name.rfind('/');
    const auto leaf=name.substr(slash==name.npos?0:slash+1);
    const auto folder=slash==name.npos?string_view{}:name.substr(0,slash);
    const auto dot=leaf.rfind('.');
    if(leaf.empty() || leaf.front()=='.' || dot==leaf.npos || dot==0 || leaf[dot-1]==' ' ||
       std::any_of(leaf.begin(),leaf.end(),[](unsigned char c){return c<32 || c==127;})) return 0;
    if(folder=="map-sources") {
        return leaf.size()==21 && leaf.ends_with(".json") &&
            leaf.substr(0,16).find_first_not_of("0123456789abcdef")==leaf.npos ? map_limits::source_bytes : 0;
    }
    if(slash!=name.npos && (folder.empty() ||
        std::find(folders.begin(),folders.end(),folder)==folders.end())) return 0;
    // Reject reserved Windows device names on every platform.
    string stem(leaf.substr(0,leaf.find('.')));
    for(char& ch:stem) if(ch>='a' && ch<='z') ch=char(ch-'a'+'A');
    if(stem=="CON" || stem=="AUX" || stem=="NUL" || stem=="PRN" || stem=="CONIN$" || stem=="CONOUT$" ||
       (stem.size()==4 && stem.back()>='0' && stem.back()<='9' && (stem.starts_with("COM") || stem.starts_with("LPT")))) return 0;

    if(name=="maps.json") return map_limits::index_bytes;
    if(name=="skins/library.json") return 32*MiB;
    if(name=="profile.json" || name=="phone.json" || name=="activities.json" || name==RideJournal::filename ||
       name=="challenges/archive.json" || name=="challenges/archive-v2.json") return 16*MiB;
    if(folder=="scenes" && leaf.ends_with(".fzscene")) return Scenery::file_limit;
    if(folder=="playback" && leaf.ends_with(".jsonl")) return 16*MiB;
    if((folder=="audio" || folder=="audio/bike" || folder=="audio/trail") && (leaf=="checkpoint.wav" ||
        std::any_of(sound_slots.begin(),sound_slots.end(),[&](auto slot){return leaf==slot.file;}))) return 16*MiB;
    if(!leaf.ends_with(".json")) return 0;
    if(folder=="stories") return 128000;
    if(folder=="stories/progress") return 2*MiB;
    if(folder=="routes" || folder=="records") return 32*MiB;
    return 0;
}

struct Zip {
    mz_zip_archive state{};
    Zip()=default;
    Zip(const Zip&)=delete;
    ~Zip() { if(state.m_pState) mz_zip_end(&state); }
};
using File=std::unique_ptr<std::FILE,decltype(&std::fclose)>;
File open_file(const fs::path& path,bool writing) {
#ifdef _WIN32
    return {::_wfopen(path.c_str(),writing?L"wbx":L"rb"),std::fclose};
#else
    return {std::fopen(path.c_str(),writing?"wbx":"rb"),std::fclose};
#endif
}
struct Payload {
    fs::path path;
    string name;
    std::uint64_t size;
};

struct ArchiveBudget {
    std::uint64_t profile=0,maps=0;
    std::size_t sources=0;
    void add(string_view name,std::uint64_t size) {
        const auto bound=limit(name);
        require(bound && size<=bound,"备份含有不支持的文件或数据过大");
        if(name.starts_with("map-sources/")) {
            require(++sources<=map_limits::revisions && size<=map_limits::library_bytes-maps,
                    "备份中的地图数量或容量超限");
            maps+=size;
        } else if(name!="maps.json") {
            require(size<=ProfileArchive::profile_bytes-profile,"存档过大，请先单独保存大型作品");
            profile+=size;
        }
    }
};

std::vector<Payload> contents(const fs::path& root,string_view index) {
    std::vector<Payload> files;
    ArchiveBudget budget;
    // Archive the exact snapshot that was validated. A directory scan would
    // also pick up deleted revisions and files left by an interrupted write.
    if(!index.empty()) {
        budget.add("maps.json",index.size());
        files.push_back({{},"maps.json",index.size()});
        for(const auto& relative:MapLibrary::source_paths(index)) {
            const auto path=root/relative;
            require(plain_folder(path.parent_path()) && plain_file(path),"地图库缺少原稿");
            const auto n=fs::file_size(path);
            auto name=generic_path_utf8(relative);
            budget.add(name,n);
            files.push_back({path,std::move(name),n});
        }
    }
    for(string_view folder:folders) {
        auto dir=root;
        bool valid=true;
        for(const auto& part:fs::path(folder)) {
            dir/=part;
            if(!plain_folder(dir)) { valid=false; break; }
        }
        if(!valid) continue;
        for(const auto& entry:fs::directory_iterator(dir)) {
            if(!fs::is_regular_file(entry.symlink_status())) continue;
            auto name=generic_path_utf8(entry.path().lexically_relative(root));
            if(name=="maps.json" || !limit(name)) continue;
            const auto n=entry.file_size();
            require(files.size()<max_entries,"存档文件过多");
            budget.add(name,n);
            files.push_back({entry.path(),std::move(name),n});
        }
    }
    require(std::any_of(files.begin(),files.end(),[](const auto& f){return f.name=="profile.json";}),
        "请先保存当前档案");
    return files;
}

void validate_entry(const fs::path& p,const string& name) {
    if(name=="profile.json") {
        PlayerProfile profile;
        require(load_player_profile(p.string(),profile,ProfileFormat::CurrentOnly),"备份中的骑行档案无效");
    } else if(name=="phone.json") {
        Phone phone;
        require(phone.load(p.string()),"备份中的手机进度无效");
    } else if(name==RideJournal::filename) {
        RideJournal journal;
        require(journal.open(p.parent_path()),"骑行记录或荣誉版本不支持，原档未改动");
    } else if(name=="activities.json") {
        ActivityProgress progress;
        require(progress.load(p.string()),"活动进度无效");
    } else if(name.starts_with("routes/")) {
        const auto r=load_route_json(p.string());
        require(r && !r->campus.empty() && !r->id.empty() && name=="routes/"+r->campus+"_"+r->id+".json" &&
            !r->id.starts_with("official-") && !r->id.starts_with("designed-"),"备份中的自定路线无效");
    } else if(name.starts_with("scenes/")) {
        const auto scene=Scenery::read(p);
        require(name=="scenes/"+scene.campus+".fzscene" ||
                name=="scenes/"+local_stem(scene.campus,scene.revision)+".fzscene","地图布置与地图不匹配");
    } else if(name.starts_with("stories/") && !name.starts_with("stories/progress/")) {
        validate_archived_story(p);
    } else if(name.starts_with("playback/")) {
        auto ride=read_playback(p);
        const auto matches=[&](const string& stem) {
            const auto base="playback/"+stem+"_"+ride.kind;
            return name==base+".jsonl" || (ride.version==4 && name==base+"_v4.jsonl");
        };
        require(matches(ride.campus) || matches(local_stem(ride.campus,ride.record.revision)),"回放与地图不匹配");
    } else if(name.starts_with("records/")) {
        require(load_record_json(p.string()).has_value(),"备份中的计时纪录无效");
    } else if(name.ends_with(".json")) {
        require(parse_json_file(p.string()).is_object(),"备份中的数据格式无效");
    }
}

void extract(const fs::path& path,const fs::path& temporary) {
    require(plain_file(path) && fs::file_size(path)<=ProfileArchive::max_bytes,"不是可恢复的备份");
    auto input=open_file(path,false);
    Zip zip;
    auto* archive=&zip.state;
    require(input && mz_zip_reader_init_cfile(archive,input.get(),0,0),"无法读取 ZIP 备份");
    const auto count=mz_zip_reader_get_num_files(archive);
    require(count>=2 && count<=max_entries+1,"请使用二代导出的备份");
    std::set<string> names;
    ArchiveBudget budget;
    // Preflight everything before writing. The marker is checked independently
    // of entry order and all writes are exclusive, inside a fresh directory.
    std::vector<string> paths;
    for(mz_uint i=0;i<count;++i) {
        mz_zip_archive_file_stat st{};
        require(mz_zip_reader_file_stat(archive,i,&st) && !st.m_is_directory && !st.m_is_encrypted &&
                st.m_is_supported && ((st.m_external_attr>>16)&0170000)!=0120000,"备份中有不支持的条目");
        string name(st.m_filename);
        require(mz_zip_reader_get_filename(archive,i,nullptr,0)==name.size()+1 &&
                names.insert(name).second,"备份中有重名或非法条目");
        if(name==marker) {
            require(st.m_uncomp_size>0 && st.m_uncomp_size<=4096,"缺少备份清单");
            string text(st.m_uncomp_size,'\0');
            require(mz_zip_reader_extract_to_mem(archive,i,text.data(),text.size(),0),"备份清单损坏");
            const auto info=parse_json(text);
            require(info.string_or("schema","")=="forzero-backup-v1" &&
                    info.number_or("entries",0)==count-1,"请使用二代导出的完整备份");
        } else {
            budget.add(name,st.m_uncomp_size);
        }
        paths.push_back(std::move(name));
    }
    require(names.contains(string(marker)) && names.contains("profile.json"),"缺少档案或备份清单");
    for(mz_uint i=0;i<count;++i) {
        const auto& name=paths[i];
        if(name==marker) continue;
        const auto destination=temporary/path_from_utf8(name);
        fs::create_directories(destination.parent_path());
        auto output=open_file(destination,true);
        require(output && mz_zip_reader_extract_to_cfile(archive,i,output.get(),0) &&
                std::fclose(output.release())==0,"解压失败，原档案已保留");
    }
    // Check the original ZIP membership before any legacy index migration.
    if(names.contains("maps.json")) {
        std::ifstream file(temporary/"maps.json",std::ios::binary);
        const string index{std::istreambuf_iterator<char>(file),{}};
        const auto sources=MapLibrary::source_paths(index);
        require(sources.size()==budget.sources,"备份地图与索引不一致");
        for(const auto& source:sources)
            require(names.contains(generic_path_utf8(source)),"备份缺少地图原稿");
    } else require(!budget.sources,"备份缺少地图库索引");
    MapLibrary library(temporary);
    library.load(true);
    library.verify_sources();
    MapValidationScope scope(library.maps());
    for(auto& name:paths) if(name!=marker && name!="maps.json" && !name.starts_with("map-sources/")) {
        validate_entry(temporary/path_from_utf8(name),name);
    }
}
} // namespace

ProfileArchive::ProfileArchive(fs::path root):root_(std::move(root)) {
    std::error_code ec;
    if(root_.empty() || !fs::is_regular_file(root_/"next-profile.txt",ec)) return;
    std::ifstream file(root_/"next-profile.txt");
    string id;
    file.width(21);
    if(!(file>>id) || !valid_id(id)) return;
    const auto slot=root_/"profiles"/id;
    if(plain_folder(root_/"profiles") && plain_folder(slot) && plain_file(slot/"profile.json"))
        current_=next_=id;
}

fs::path ProfileArchive::active() const {
    return current_.empty()?root_:root_/"profiles"/current_;
}
string ProfileArchive::current_label() const { return label(current_); }
string ProfileArchive::next_label() const { return label(next_); }

std::vector<string> ProfileArchive::choices() const {
    std::vector<string> result{""};
    if(plain_folder(root_/"profiles")) for(const auto& e:fs::directory_iterator(root_/"profiles")) {
        const auto name=e.path().filename().string();
        if(valid_id(name) && fs::is_directory(e.symlink_status()) && plain_file(e.path()/"profile.json"))
            result.push_back(name);
    }
    std::sort(result.begin(),result.end());
    return result;
}
void ProfileArchive::choose(const string& id) {
    fs::create_directories(root_);
    const auto target=root_/"next-profile.txt";
    AtomicFile file(target,std::ios::out);
    file.stream()<<id<<'\n';
    require(file.commit(),"无法保存启动选择");
    next_=id;
}
void ProfileArchive::cycle(int direction) {
    const auto list=choices();
    const int n=int(list.size());
    const auto at=std::find(list.begin(),list.end(),next_)-list.begin();
    choose(list[(at+n+(direction<0?-1:1))%n]);
}

void ProfileArchive::backup(const fs::path& path) const {
    MapLibrary library(active());
    library.load(true,false);
    library.verify_sources(false);
    MapValidationScope scope(library.maps());
    const auto index=library.snapshot();
    const auto entries=contents(active(),index);
    const auto info=to_json_string(J::make_object({{"schema",J::make_string("forzero-backup-v1")},
        {"entries",J::make_number(double(entries.size()))}}));
    auto output=open_file(path,true);
    require(bool(output),"备份目标已存在或无法写入");
    try {
        Zip zip;
        auto* archive=&zip.state;
        require(mz_zip_writer_init_cfile(archive,output.get(),0) &&
                mz_zip_writer_add_mem(archive,marker.data(),info.data(),info.size(),1),"无法创建备份");
        for(const auto& f:entries) {
            if(f.name=="maps.json") {
                require(mz_zip_writer_add_mem(archive,f.name.c_str(),index.data(),index.size(),1),
                        "无法备份地图库索引");
                continue;
            }
            if(!f.name.starts_with("map-sources/")) validate_entry(f.path,f.name);
            auto file=open_file(f.path,false);
            require(file && mz_zip_writer_add_cfile(archive,f.name.c_str(),file.get(),f.size,nullptr,
                    nullptr,0,1,nullptr,0,nullptr,0),"备份中断，请检查存储空间");
        }
        require(mz_zip_writer_finalize_archive(archive) && mz_zip_writer_end(archive) &&
                std::fclose(output.release())==0 && fs::file_size(path)<=max_bytes,"备份未完整写入");
    } catch(...) {
        output.reset();
        std::error_code error;
        fs::remove(path,error);
        throw;
    }
}

void ProfileArchive::add_profile(const fs::path& archive) {
    const auto base=root_/"profiles";
    fs::create_directories(base);
    require(plain_folder(base),"档案文件夹无效");
    auto number=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    string id;
    do { id=std::to_string(number++); } while(fs::exists(base/id) || fs::exists(base/(id+".part")));
    const auto stage=base/(id+".part");
    require(fs::create_directory(stage),"无法创建临时档案");
    try {
        if(!archive.empty()) extract(archive,stage);
        else require(save_player_profile({},(stage/"profile.json").string()),"无法创建档案");
        const auto target=base/id;
#ifdef _WIN32
        // A reader of the staging directory or one of its just-closed files
        // can briefly block a Windows directory rename. Retry only publication.
        for(int delay=8;;delay*=2) {
            std::error_code ec;
            fs::rename(stage,target,ec);
            if(!ec) break;
            if(delay>128 || (ec!=std::errc::permission_denied && ec!=std::errc::device_or_resource_busy)
                         || fs::exists(target))
                throw fs::filesystem_error("cannot rename",stage,target,ec);
            std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        }
#else
        fs::rename(stage,target);
#endif
        choose(id);
    } catch(...) {
        // This directory was created exclusively above. No other profile is removed.
        std::error_code ec;
        fs::remove_all(stage,ec);
        throw;
    }
}
void ProfileArchive::restore(const fs::path& archive) {
    require(!archive.empty(),"未选择备份");
    add_profile(archive);
}
void ProfileArchive::create() { add_profile({}); }
} // namespace forzero
