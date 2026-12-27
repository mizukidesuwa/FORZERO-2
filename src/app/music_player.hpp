#pragma once

#include "platform/music_stream.hpp"
#include "race/journey_page.hpp"
#include "race/music_view.hpp"
#include <vector>
#include <string>
#include <string_view>

namespace forzero {

// One device-local collection. No background media service or device enumeration.
class MusicPlayer {
public:
    enum class Scene { Menu, Ride, Race };
    struct Track {
        std::string id,title,artist;
        audio::MusicInfo info;
    };
    explicit MusicPlayer(audio::MusicStream&,std::filesystem::path assets,
                         std::filesystem::path library={},bool read_only=false);
    void update(Scene scene,double dt,bool audible,bool outside,std::string_view map_music={});
    void save();
    void command(std::string_view id);
    void page(JourneyView& view) const;
    MusicView view(int volume) const;
    void search(std::string text);
    bool editing() const {return searching_;}
    const std::string& query() const {return query_;}
    bool back();
    bool can_import() const;
    // Probe on the document worker. The main thread publishes the verified
    // private copy with a rename on the same filesystem.
    static Track inspect(const std::filesystem::path& path);
    void add(Track track,const std::filesystem::path& staged,std::string fallback);
    std::string notice();
    bool mini() const;
    bool follows_system() const {return !explicit_play_;}
private:
    enum Startup { Automatic, Resume, Manual, Off };
    enum Tab { All, Likes, List, Queue };
    enum Mode { Ordered, Shuffle, RepeatList, RepeatTrack };
    enum Display { Temporary, Always, ByHand, Hidden };
    using IDs=std::vector<std::string>;
    audio::MusicStream& stream_;
    std::filesystem::path assets_,library_;
    std::vector<Track> tracks_;
    IDs liked_,list_,queue_,order_;
    int current_=0, tab_=All, sheet_=0, startup_=Automatic, mode_=Ordered, display_=Temporary;
    int options_=-1;
    bool settings_=false, searching_=false, sorted_=false, readonly_=false;
    bool started_=false, automatic_=true, paused_=false, explicit_play_=false, external_=false;
    bool audible_=false, dirty_=false, pinned_=false, dismissed_=false;
    double last_=0, gap_=0, banner_=0, save_in_=0;
    std::string query_, notice_;
    unsigned random_=0x6c1702u;
    Scene scene_=Scene::Ride;
    int map_track_=-1;
    bool map_pending_=false;
    bool load();
    bool write();
    int find(std::string_view id) const;
    IDs selection() const;
    void start(int track,double offset=0);
    void step(int direction,bool ended=false);
    void choose(int track);
    unsigned random();
};

} // namespace forzero
