#include "app/music_player.hpp"
#include "core/atomic_file.hpp"
#include "core/json.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <utility>
#include <stdexcept>

namespace forzero {
namespace {
namespace fs=std::filesystem;
using J=JsonValue;
using std::string;
using std::string_view;
constexpr int official=4, per_page=3, max_local=256;
constexpr float soundtrack_level=.16f;
constexpr char soundtrack_credit[]="官方音乐";
bool contains(const std::vector<string>& items,string_view id) {
    return std::find(items.begin(),items.end(),id)!=items.end();
}
void toggle(std::vector<string>& items,const string& id) {
    if(!std::erase(items,id)) items.push_back(id);
}
bool local_id(const string& s) {
    return s.size()>=2 && s.size()<=22 && s[0]=='m' && s.find_first_not_of("0123456789",1)==string::npos;
}
string label(string value) {
    char text[193]{};
    SDL_utf8strlcpy(text,value.c_str(),sizeof(text));
    value=text;
    std::erase_if(value,[](unsigned char ch){return ch<32 || ch==127;});
    return value;
}
// Only read short, plain title and artist fields. Ignore artwork, unknown tag
// variants and damaged tags; the system picker name is the fallback.
void tags(const fs::path& file,MusicPlayer::Track& track) {
    std::ifstream input(file,std::ios::binary);
    std::array<unsigned char,10> header{};
    auto read=[&]{return bool(input.read(reinterpret_cast<char*>(header.data()),header.size()));};
    if(!read() || std::memcmp(header.data(),"ID3",3) || (header[3]!=3 && header[3]!=4) || header[5]) return;
    const bool v4=header[3]==4;
    auto size=[&](int start,int bits) {
        unsigned n=0;
        for(int i=start;i<start+4;++i) n=(n<<bits)+header[i];
        return n;
    };
    unsigned left=std::min(size(6,7),1024u*1024u);
    for(int i=0;i<64 && left>=10 && read() && header[0];++i) {
        const auto n=size(4,v4?7:8);
        if(n>left-10) break;
        left-=n+10;
        const string_view id(reinterpret_cast<const char*>(header.data()),4);
        if(header[9] || n<2 || n>1024 || (id!="TIT2" && id!="TPE1")) {
            input.seekg(n,std::ios::cur);
            continue;
        }
        std::array<char,1026> data{};
        if(!input.read(data.data(),n)) break;
        const auto enc=static_cast<unsigned char>(data[0]);
        if(enc>3) continue;
        const char* formats[]={"ISO-8859-1","UTF-16","UTF-16BE","UTF-8"};
        if(char* value=SDL_iconv_string("UTF-8",formats[enc],data.data()+1,n+1)) {
            (id=="TIT2"?track.title:track.artist)=label(value);
            SDL_free(value);
        }
    }
}
} // namespace

MusicPlayer::MusicPlayer(audio::MusicStream& stream,fs::path assets,fs::path library,bool read_only)
    :stream_(stream),assets_(std::move(assets)),library_(std::move(library)),
    tracks_{{"firstlight","第一束晨光",soundtrack_credit,{103.6}},
            {"coastline","沿水慢行",soundtrack_credit,{114.4}},
            {"slipstream","风从身后过",soundtrack_credit,{96.35}},
            {"reservoir","水坝暮色",soundtrack_credit,{59.4}}},
    readonly_(read_only || library_.empty()) {
    if(!library_.empty() && !load()) {
        tracks_.resize(official);
        liked_.clear();list_.clear();queue_.clear();order_.clear();
        startup_=Manual;
        current_=mode_=display_=0;
        last_=0;
        readonly_=true;
        notice_="曲库无法读取，原件已保留";
    }
    automatic_=startup_==Automatic;
    paused_=startup_==Manual || startup_==Off;
    if(startup_!=Resume) last_=0;
}

int MusicPlayer::find(string_view id) const {
    for(int i=0;i<int(tracks_.size());++i) if(tracks_[i].id==id) return i;
    return -1;
}

bool MusicPlayer::load() {
    try {
        if(!fs::exists(library_)) return true;
        if(!fs::is_directory(fs::symlink_status(library_))) return false;
        const auto index=library_/"library.json";
        if(!fs::exists(index)) return true;
        if(!fs::is_regular_file(fs::symlink_status(index)) || fs::file_size(index)>512*1024) return false;
        std::ifstream input(index,std::ios::binary);
        if(!input) return false;
        const J doc=parse_json(string(std::istreambuf_iterator<char>(input),{}));
        if(doc.at("version").as_int()!=1) return false;
        for(const auto& item:doc.at("local").as_array()) {
            Track t{item.at("id").as_string(),label(item.at("title").as_string()),
                    label(item.at("artist").as_string()),
                    {item.at("length").as_number(),float(item.at("trim").as_number())}};
            if(!local_id(t.id) || find(t.id)>=0 || int(tracks_.size())>=max_local+official ||
               t.title.empty() || !(t.info.trim>0 && t.info.trim<=1 && t.info.seconds>=.25 && t.info.seconds<=3600))
                return false;
            tracks_.push_back(std::move(t));
        }
        auto read=[&](const char* key,IDs& ids){
            for(const auto& item:doc.at(key).as_array()) {
                const auto& id=item.as_string();
                if(find(id)<0 || contains(ids,id)) throw std::runtime_error("曲库索引无效");
                ids.push_back(id);
            }
        };
        read("liked",liked_); read("list",list_); read("queue",queue_); read("order",order_);
        current_=find(doc.at("current").as_string());
        last_=doc.at("position").as_number();
        startup_=doc.at("startup").as_int();
        mode_=doc.at("mode").as_int();
        display_=doc.at("display").as_int();
        sorted_=doc.bool_or("sorted",false);
        return current_>=0 && last_>=0 && last_<=3601 && startup_>=Automatic && startup_<=Off &&
               mode_>=Ordered && mode_<=RepeatTrack && display_>=Temporary && display_<=Hidden;
    } catch(const std::exception&) {return false;}
}

bool MusicPlayer::write() {
    if(readonly_) return false;
    try {
        fs::create_directories(library_);
        if(!fs::is_directory(fs::symlink_status(library_))) return false;
        J::Array files;
        for(std::size_t i=official;i<tracks_.size();++i) {
            const auto& t=tracks_[i];
            files.push_back(J::make_object({{"id",J::make_string(t.id)},{"title",J::make_string(t.title)},
                {"artist",J::make_string(t.artist)},{"trim",J::make_number(t.info.trim)},
                {"length",J::make_number(t.info.seconds)}}));
        }
        auto ids=[](const IDs& list){
            J::Array a;
            for(const auto& id:list) a.push_back(J::make_string(id));
            return J::make_array(std::move(a));
        };
        auto json=J::make_object({{"version",J::make_number(1)},{"local",J::make_array(std::move(files))},
            {"current",J::make_string(tracks_[current_].id)},{"position",J::make_number(started_?stream_.position():last_)},
            {"startup",J::make_number(startup_)},{"mode",J::make_number(mode_)},{"display",J::make_number(display_)},
            {"sorted",J::make_bool(sorted_)},{"liked",ids(liked_)},{"list",ids(list_)},
            {"queue",ids(queue_)},{"order",ids(order_)}});
        AtomicFile f(library_/"library.json");
        f.stream()<<to_json_string(json)<<'\n';
        return f.commit();
    } catch(const std::exception&) {return false;}
}

void MusicPlayer::save() {
    if(!readonly_ && (dirty_ || (startup_==Resume && started_)) && !write())
        notice_="无法保存曲库，请检查剩余空间";
    save_in_=15;
    dirty_=false;
}

bool MusicPlayer::can_import() const {
    return !readonly_ && int(tracks_.size())<max_local+official;
}
MusicPlayer::Track MusicPlayer::inspect(const fs::path& path) {
    Track track;
    track.info=audio::inspect_mp3(path);
    tags(path,track);
    return track;
}
void MusicPlayer::add(Track t,const fs::path& staged,string fallback) {
    if(!can_import()) throw std::runtime_error("曲库不可写或已满");
    if(t.title.empty()) t.title=label(std::move(fallback));
    if(t.title.empty()) t.title="本地音乐 "+std::to_string(tracks_.size()-official+1);
    if(t.artist.empty()) t.artist="本地导入";
    fs::create_directories(library_);
    if(!fs::is_directory(fs::symlink_status(library_))) throw std::runtime_error("曲库路径无效");
    auto stamp=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    do { t.id="m"+std::to_string(stamp++); } while(find(t.id)>=0 || fs::exists(fs::symlink_status(library_/(t.id+".mp3"))));
    const auto file=library_/(t.id+".mp3");
    fs::rename(staged,file);
    tracks_.push_back(std::move(t));
    if(!write()) {
        tracks_.pop_back();
        std::error_code ignored;
        fs::rename(file,staged,ignored);
        throw std::runtime_error("无法保存曲库");
    }
    query_.clear(); tab_=All; searching_=false;
    const auto all=selection();
    sheet_=int(std::find(all.begin(),all.end(),tracks_.back().id)-all.begin())/per_page;
}

MusicPlayer::IDs MusicPlayer::selection() const {
    IDs ids;
    if(tab_==All) for(const auto& track:tracks_) ids.push_back(track.id);
    else ids=tab_==Likes?liked_:tab_==List?list_:queue_;
    if(!query_.empty()) std::erase_if(ids,[&](const string& id){
        const auto& t=tracks_[find(id)];
        return !SDL_strcasestr(t.title.c_str(),query_.c_str()) && !SDL_strcasestr(t.artist.c_str(),query_.c_str());
    });
    if(sorted_ && tab_!=Queue) std::stable_sort(ids.begin(),ids.end(),[&](const string& a,const string& b){
        return SDL_strcasecmp(tracks_[find(a)].title.c_str(),tracks_[find(b)].title.c_str())<0;
    });
    return ids;
}
unsigned MusicPlayer::random() {
    random_=random_*1664525u+1013904223u;
    return random_>>8;
}
void MusicPlayer::start(int index,double offset) {
    current_=index;
    const auto& track=tracks_[current_];
    if(offset>=track.info.seconds-.05) offset=0;
    started_=true;
    paused_=false;
    last_=gap_=0;
    const auto& dir=current_<official?assets_:library_;
    stream_.play(dir/(track.id+".mp3"),std::max(0.,offset),soundtrack_level*track.info.trim);
    stream_.pause(!audible_ || (external_ && !explicit_play_));
    dismissed_=false;
    banner_=4;
    dirty_=startup_==Resume || dirty_;
}

void MusicPlayer::choose(int index) {
    if(tab_!=Queue) order_=selection();
    std::erase(queue_,tracks_[index].id);
    if(tab_==Queue) sheet_=std::min(sheet_,std::max(0,int(queue_.size())-1)/per_page);
    start(index);
}
void MusicPlayer::step(int dir,bool ended) {
    if(dir>0 && !queue_.empty()) {
        const int next=find(queue_.front());
        queue_.erase(queue_.begin());
        if(tab_==Queue) sheet_=std::min(sheet_,std::max(0,int(queue_.size())-1)/per_page);
        dirty_=true;
        start(next);
        return;
    }
    if(ended && mode_==RepeatTrack) {start(current_);return;}
    if(order_.empty()) for(const auto& t:tracks_) order_.push_back(t.id);
    const int n=int(order_.size());
    const auto pos=std::find(order_.begin(),order_.end(),tracks_[current_].id);
    const int at=pos==order_.end()?(dir==1?-1:0):int(pos-order_.begin());
    if(ended && mode_==Ordered && at==n-1) {
        paused_=true;
        started_=false;
        last_=0;
        dirty_=true;
        return;
    }
    const int delta=(mode_==Shuffle && n>1 && dir>0)?int(random()%unsigned(n-1))+1:dir;
    start(find(order_[(at+n+delta)%n]));
}

void MusicPlayer::update(Scene scene,double dt,bool audible,bool outside,string_view map_music) {
    scene_=scene;
    int track=-1;
    if(!map_music.empty())
        for(int i=0;i<official;++i) if(tracks_[i].id==map_music) track=i;
    if(track!=map_track_) {
        if(automatic_ && started_ && current_==map_track_) {stream_.stop(); started_=false; gap_=0;}
        map_track_=track;
        map_pending_=track>=0;
    }
    audible_=audible;
    external_=outside;
    banner_=std::max(0.,banner_-dt);
    const bool blocked=!audible || (outside && !explicit_play_) || startup_==Off;
    if(started_) stream_.pause(paused_ || blocked);
    if(!blocked && !paused_) {
        if(automatic_ && scene==Scene::Ride && map_pending_) {
            map_pending_=false;
            if(!started_ || current_!=map_track_) start(map_track_);
        } else if(started_ && stream_.ended()) {
            if(stream_.failed()) {
                notice_="这首音乐无法读取，文件已保留";
                paused_=true;
                started_=false;
                last_=0;
            } else if(automatic_) {
                gap_=14+random()%24;
                started_=false;
            } else step(1,true);
        } else if(!started_ && (gap_-=dt)<=0) {
            if(automatic_) {
                // Let a piece finish across menu, map and short race transitions.
                int next=int(scene);
                if(scene==Scene::Ride && map_track_>=0 && current_!=map_track_) next=map_track_;
                else if(stream_.ended() && next==current_) next=(next+1+int(random()%2))%3;
                start(next);
            } else start(current_,last_);
        }
    }
    save_in_-=dt;
    if(dirty_ || (save_in_<=0 && startup_==Resume && started_ && !blocked && !paused_)) save();
}

bool MusicPlayer::mini() const {
    if(dismissed_ || display_==Hidden || startup_==Off) return false;
    return pinned_ || display_==Always || (banner_>0 && (display_==Temporary || explicit_play_));
}
void MusicPlayer::search(string text) {
    query_=label(std::move(text));
    sheet_=0;
}
bool MusicPlayer::back() {
    if(searching_) searching_=false;
    else if(settings_) settings_=false;
    else if(options_>=0) options_=-1;
    else return false;
    return true;
}
void MusicPlayer::command(string_view id) {
    if(id=="mini") {
        if(display_==Hidden || startup_==Off) {notice_="请在手机音乐设置中开启迷你控制";return;}
        dismissed_=mini();
        pinned_=!dismissed_;
        return;
    }
    if(id=="settings") {settings_=true;searching_=false;return;}
    if(id=="back") {back();return;}
    if(id=="search") {searching_=!searching_;return;}
    if(id=="clear") {search({});searching_=false;return;}
    searching_=false;
    if(id.starts_with("tab-") && id.size()==5 && id.back()>='0' && id.back()<='3') {
        tab_=id.back()-'0';sheet_=0;return;
    }
    if(id=="earlier") {sheet_=std::max(0,sheet_-1);return;}
    if(id=="later") {if((sheet_+1)*per_page<int(selection().size())) ++sheet_;return;}
    if(id.starts_with("more-")) {options_=find(id.substr(5));return;}
    dirty_=true;
    if(id=="sort") {sorted_=!sorted_;sheet_=0;return;}
    if(id=="startup") {
        startup_=(startup_+1)%4;
        if(startup_==Off) {paused_=true;stream_.pause(true);}
        if(startup_==Automatic) command("auto");
        return;
    }
    if(id=="mode") {mode_=(mode_+1)%4;return;}
    if(id=="display") {display_=(display_+1)%4;dismissed_=pinned_=false;return;}
    if(id=="liked" || id=="list" || id=="queue") {
        const auto& track=tracks_[options_>=0?options_:current_];
        auto& target=id=="liked"?liked_:id=="list"?list_:queue_;
        toggle(target,track.id);
        sheet_=std::min(sheet_,std::max(0,int(selection().size())-1)/per_page);
        options_=-1;
        return;
    }
    if(startup_==Off) {notice_="音乐已关闭，可在音乐设置中开启";return;}
    if(id=="auto") {
        if(automatic_ && !paused_ && started_) return;
        order_.clear();
        automatic_=true;
        map_pending_=map_track_>=0;
        paused_=explicit_play_=false;
        gap_=0;
        if(started_ && current_!=int(scene_)) {started_=false;stream_.stop();}
        return;
    }
    const bool was_playing=started_ && !paused_ && !(external_ && !explicit_play_);
    automatic_=false;
    explicit_play_=true;
    if(id=="toggle") {
        if(!started_) start(current_,last_);
        else {paused_=was_playing;stream_.pause(paused_ || !audible_);}
    } else if(id=="prev" || id=="next") step(id=="prev"?-1:1);
    else if(id=="rewind" || id=="forward") {
        const double at=started_?stream_.position():last_;
        const double t=std::clamp(at+(id=="rewind"?-10:10),0.,std::max(0.,tracks_[current_].info.seconds-.2));
        start(current_,t);
        paused_=!was_playing;
        stream_.pause(paused_ || !audible_);
    } else if(id.starts_with("play-")) {
        if(const int pick=find(id.substr(5));pick>=0) choose(pick);
    }
}
std::string MusicPlayer::notice() {return std::exchange(notice_,{});}

MusicView MusicPlayer::view(int volume) const {
    const auto& t=tracks_[current_];
    const bool playing=started_ && stream_.playing();
    const char* status=startup_==Off?"已关闭":!audible_?"静音或输出不可用":external_ && !explicit_play_?
        "已为外部声音暂停":paused_?"已暂停":automatic_?(gap_>0?"自动配乐间歇":"自动配乐"):"手动播放";
    return {t.title,t.artist,status,started_?stream_.position():last_,t.info.seconds,
            volume,current_<official?current_:3,playing,automatic_,contains(liked_,t.id),mini()};
}

void MusicPlayer::page(JourneyView& v) const {
    auto& p=v.page;
    const string focus=v.focus>=0 && v.focus<int(p.rows.size())?p.rows[v.focus].id:"toggle";
    p={};
    p.format=JourneyPage::Music;
    auto row=[&](string id,string title,string detail="",bool on=true){
        p.rows.push_back({std::move(title),std::move(detail),std::move(id),on});
    };
    constexpr const char* modes[]={"顺序播放","随机播放","列表循环","单曲循环"};
    constexpr const char* displays[]={"切歌时显示","常显","仅手动时","隐藏"};
    constexpr const char* starts[]={"自动配乐","接着上次","仅手动","关闭音乐"};
    if(settings_ || options_>=0) {
        p.title=settings_?tracks_[current_].title:tracks_[options_].title;
        p.subtitle=settings_?tracks_[current_].artist:tracks_[options_].artist;
        if(settings_) {
            row("startup","下次启动",starts[startup_]);
            row("mode","手动选曲",modes[mode_]);
            row("display","迷你控制",displays[display_]);
            row("auto","切回自动配乐","按场景选曲",startup_!=Off);
            row("mini",mini()?"收起迷你控制":"呼出迷你控制","骑行时显示",startup_!=Off && display_!=Hidden);
            p.body="手动选曲会一直播放到队列或列表结束。\n切回自动后，系统根据场景选曲。";
        } else {
            const auto& id=tracks_[options_].id;
            row("queue",contains(queue_,id)?"移出队列":"加入队列","优先播放");
            row("list",contains(list_,id)?"移出歌单":"加入歌单","我的歌单");
            row("liked",contains(liked_,id)?"取消收藏":"收藏","我的收藏");
            p.body=options_>=official?"本地导入，只保留游戏内副本":"FORZERO 2 游戏原声";
        }
        row("back","返回音乐");
    } else {
        p.title="音乐";
        row("toggle","播放");
        row("settings","设置");
        row("prev","上首"); row("next","下首");
        row("rewind","-10"); row("forward","+10");
        row("liked","收藏"); row("auto","自动");
        row("softer","-"); row("louder","+");
        constexpr const char* tabs[]={"全部","收藏","歌单","队列"};
        for(int i=0;i<4;++i) row("tab-"+std::to_string(i),tabs[i],i==tab_?"selected":"");
        row("search",searching_?"完成":query_.empty()?"搜索曲名或作者":query_,searching_?query_+"|":"");
        row("clear","清空","",!query_.empty());
        row("sort",sorted_?"标题":"添加顺序","",tab_!=Queue);
        row("import","导入","",can_import());
        const auto ids=selection();
        const int count=int(ids.size()),first=sheet_*per_page;
        p.subtitle=std::to_string(sheet_+1)+'/'+std::to_string(std::max(1,(count+per_page-1)/per_page));
        p.body=!query_.empty()?"没有匹配的曲目":tab_==Queue?"点曲目旁的更多，加入队列":
               tab_==List?"点曲目旁的更多，加入歌单":"还没有收藏";
        for(int i=first;i<std::min(count,first+per_page);++i) {
            const auto& t=tracks_[find(ids[i])];
            row("play-"+t.id,t.title,t.artist);
            row("more-"+t.id,"更多");
        }
        row("earlier","上一页","",first>0);
        row("later","下一页","",first+per_page<count);
    }
    v.focus=0;
    for(int i=0;i<int(p.rows.size());++i) if(p.rows[i].enabled && p.rows[i].id==focus) v.focus=i;
    v.sheets.assign(p.rows.size(),0);
    v.sheet=0;v.pages=1;v.scroll={};v.reveal=false;
}

} // namespace forzero
