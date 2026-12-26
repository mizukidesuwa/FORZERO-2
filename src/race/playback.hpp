#pragma once

#include "race/activities.hpp"
#include "race/journey_page.hpp"
#include "race/rivals.hpp"
#include "race/skin.hpp"
#include "sim/bike_style.hpp"
#include "sim/ride_sky.hpp"

#include <array>
#include <deque>
#include <memory>

namespace forzero {

enum class WeatherKind;
enum class PlaybackCommand { Toggle, Previous, Next, Rate, Switch, Map, Camera, Exit };

// Presentation samples never feed back into physics or leaderboard records.
struct PlaybackFrame {
    double ms, scene, traffic;
    Vec3 position;
    double heading, speed, steering, travel, lean, pitch, stand, tuck, pedal;
    double front, rear, brake_pitch, yaw, slide;
    bool disconnected = false;
    double foot=0;
    std::optional<SkySample> sky{};
};

struct PlaybackTrack {
    std::vector<PlaybackFrame> frames;
    std::vector<double> splits;
    double duration() const { return frames.empty() ? 0 : frames.back().ms; }
    PlaybackFrame at(double ms) const;
    bool covers(double ms) const;
};

struct PlaybackPeer {
    int seat=-1;
    std::string name,paint;
    SkinPtr skin;
    VehicleId vehicle=VehicleId::Bike;
    PlaybackTrack track;
};

struct PlaybackRecord {
    std::string title, revision, paint, finish;
    std::string peer;
    SkinPtr skin;
    BikeStyle look{};
    BikeParts parts;
    DrivingTuning tuning{};
    VehicleId vehicle = VehicleId::Bike;
    WeatherKind weather{};
    std::optional<SkySample> sky;
    std::shared_ptr<const TrafficSystem> traffic;
    PlaybackTrack main, reference;
    std::vector<PlaybackPeer> peers;
    double duration() const { return std::max(main.duration(),reference.duration()); }
};

struct PlaybackFile {
    std::string campus,kind;
    PlaybackRecord record;
    // Only the bound map may turn this optional extension into a scene.
    std::string traffic_plan,map_hash;
};
// Decode personal, shared and backup copies with the same bounded reader.
PlaybackFile read_playback(const std::filesystem::path& path);

class Playback {
public:
    void bind(const std::string& root, const MapWorldQuery& world);
    void import_file(const std::filesystem::path& path,MapWorldQuery& world);
    std::filesystem::path share_path(const std::string& kind) const;
    void record(double dt, const Rider& rider, double scene_sec, double traffic_sec,
                const TimeTrialSession& trial, const ActivitySession& event, MapWorldQuery& world,
                const std::string& paint="classic", WeatherKind weather={}, double brake_pitch=0,
                const TrafficSystem* traffic=nullptr,SkinPtr skin={},const RivalPose* peer=nullptr,
                BikeStyle look={},const BikeParts& parts={},std::span<const RivalPose> peers={},bool chasing=false,const DrivingTuning& tuning={},
                std::optional<SkySample> sky={});
    void finish_chase(int round,int hunter,int me,const std::array<int,4>& results,const std::string& caption={});
    void clear_clip();
    JourneyPage menu() const;
    bool open(const std::string& id);
    void stop() { current_=nullptr; playing_=false; }
    bool active() const { return current_!=nullptr; }
    void update(double dt);
    void seek(double fraction);
    void command(PlaybackCommand action);
    const Rider& rider() const { return rider_; }
    std::optional<GhostPose> ghost() const { return ghost_; }
    const std::vector<RivalPose>& opponents() const { return opponents_; }
    const PlaybackTrack& comparison() const;
    const std::string& peer_name() const;
    bool roadside() const { return roadside_; }
    // Live camera continuity only. Never stored in a recording.
    unsigned view_generation() const { return view_generation_; }
    const Rider& anchor() const { return anchor_; }
    int side() const { return side_; }
    double scene_time() const { return scene_; }
    double traffic_time() const { return traffic_; }
    double brake_pitch() const { return brake_pitch_; }
    const std::string& paint_id() const { return selected_peer()?selected_peer()->paint:current_->paint; }
    const SkySample* sky() const { return shown_sky_ ? &*shown_sky_ : nullptr; }
    WeatherKind weather() const { return current_->weather; }
    const TrafficSystem* traffic() const { return current_->traffic.get(); }
    SkinPtr skin() const { return selected_peer()?selected_peer()->skin:current_->skin; }
    BikeStyle look() const { return current_->look; }
    const DrivingTuning& tuning() const { return current_->tuning; }
    const BikeParts& parts() const { return current_->parts; }

    bool playing() const { return playing_; }
    bool comparing() const { return current_ && !comparison().frames.empty(); }
    bool switched() const { return focus_!=0 && ghost_.has_value(); }
    bool map() const { return map_; }
    double rate() const;
    double time_ms() const { return ms_; }
    double duration_ms() const { return active() ? current_->duration() : 0.; }
    std::optional<double> gap_ms() const;
    const PlaybackRecord& data() const { return *current_; }
private:
    enum class Kind { None, Timed, Delivery, Chase };
    std::string root_, campus_, revision_, warning_;
    std::deque<PlaybackFrame> ring_;
    std::optional<SkySample> shown_sky_;
    double clip_clock_=0, due_=0;
    PlaybackRecord clip_, timed_, delivery_, attempt_;
    std::array<PlaybackRecord,5> chases_;
    PlaybackFrame chase_tail_{};
    std::vector<PlaybackRecord> imported_;
    Kind recording_=Kind::None;
    double last_ms_=0, interval_=112;
    bool terminal_=false;
    std::array<bool,3> missing_{};
    std::array<std::optional<PlaybackFrame>,3> last_peer_{};
    std::vector<RivalPose> opponents_;
    std::size_t focus_=0;
    std::size_t shown_focus_=0;
    int shown_shot_=-1;
    unsigned view_generation_=0;
    const PlaybackPeer* selected_peer() const {
        return switched() && !current_->peers.empty()?&current_->peers.at(focus_-1):nullptr;
    }
    const PlaybackRecord* current_=nullptr;
    bool playing_=false, roadside_=false, map_=false;
    int rate_=0, side_=1;
    double ms_=0, scene_=0, traffic_=0, brake_pitch_=0;
    Rider rider_, anchor_;
    std::optional<GhostPose> ghost_;
    void refresh(bool discontinuity=false);
    double clip_duration() const;
    void save(const PlaybackRecord& record, const char* type);
    void load(PlaybackRecord& result, const char* type);
};

} // namespace forzero
