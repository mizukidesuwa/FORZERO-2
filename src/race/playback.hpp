#pragma once

#include "race/activities.hpp"
#include "race/journey_page.hpp"
#include "race/rivals.hpp"
#include "race/skin.hpp"
#include "sim/bike_style.hpp"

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
};

struct PlaybackTrack {
    std::vector<PlaybackFrame> frames;
    std::vector<double> splits;
    double duration() const { return frames.empty() ? 0 : frames.back().ms; }
    PlaybackFrame at(double ms) const;
    bool covers(double ms) const;
};

struct PlaybackRecord {
    std::string title, revision, paint, finish;
    std::string peer;
    SkinPtr skin;
    BikeStyle look{};
    BikeParts parts;
    VehicleId vehicle = VehicleId::Bike;
    WeatherKind weather{};
    std::shared_ptr<const TrafficSystem> traffic;
    PlaybackTrack main, reference;
    double duration() const { return std::max(main.duration(),reference.duration()); }
};

class Playback {
public:
    void bind(const std::string& root, const MapWorldQuery& world);
    void record(double dt, const Rider& rider, double scene_sec, double traffic_sec,
                const TimeTrialSession& trial, const ActivitySession& event, MapWorldQuery& world,
                const std::string& paint="classic", WeatherKind weather={}, double brake_pitch=0,
                const TrafficSystem* traffic=nullptr,SkinPtr skin={},const RivalPose* peer=nullptr,
                BikeStyle look={},const BikeParts& parts={});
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
    bool roadside() const { return roadside_; }
    const Rider& anchor() const { return anchor_; }
    int side() const { return side_; }
    double scene_time() const { return scene_; }
    double traffic_time() const { return traffic_; }
    double brake_pitch() const { return brake_pitch_; }
    const std::string& paint_id() const { return current_->paint; }
    WeatherKind weather() const { return current_->weather; }
    const TrafficSystem* traffic() const { return current_->traffic.get(); }
    SkinPtr skin() const { return current_->skin; }
    BikeStyle look() const { return current_->look; }
    const BikeParts& parts() const { return current_->parts; }

    bool playing() const { return playing_; }
    bool comparing() const { return current_ && !current_->reference.frames.empty(); }
    bool switched() const { return switched_ && ghost_.has_value(); }
    bool map() const { return map_; }
    double rate() const;
    double time_ms() const { return ms_; }
    double duration_ms() const { return active() ? current_->duration() : 0.; }
    std::optional<double> gap_ms() const;
    const PlaybackRecord& data() const { return *current_; }
private:
    enum class Kind { None, Timed, Delivery };
    std::string root_, campus_, revision_, warning_;
    std::deque<PlaybackFrame> ring_;
    double clip_clock_=0, due_=0;
    PlaybackRecord clip_, timed_, delivery_, attempt_;
    Kind recording_=Kind::None;
    double last_ms_=0, interval_=112;
    bool terminal_=false, missing_peer_=false;
    std::optional<PlaybackFrame> last_peer_;
    const PlaybackRecord* current_=nullptr;
    bool playing_=false, roadside_=false, switched_=false, map_=false;
    int rate_=0, side_=1;
    double ms_=0, scene_=0, traffic_=0, brake_pitch_=0;
    Rider rider_, anchor_;
    std::optional<GhostPose> ghost_;
    void refresh();
    double clip_duration() const;
    void save(const PlaybackRecord& record, const char* type);
    void load(PlaybackRecord& result, const char* type);
};

} // namespace forzero
