#pragma once

#include "race/activities.hpp"
#include "race/journey_page.hpp"
#include "race/rivals.hpp"
#include "race/skin.hpp"
#include "sim/bike_style.hpp"
#include "sim/ride_sky.hpp"

#include <array>
#include <set>
#include <memory>

namespace forzero {

enum class WeatherKind;
enum class PlaybackRouteAction { Mark, Undo, Preview, Continue, Save, Cancel };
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
    double crash=0,roll=0,impact=0,air_pitch=0,air_yaw=0,lift=0;
    std::optional<Vec3> target{};
};

// A nearby vehicle, moving cone or barrier part. Model numbers below zero
// encode the four work-zone parts, never a GPU resource or a live body.
struct PlaybackObject {
    int id,model;
    Vec3 position;
    rigid::Frame axes;
    double opacity;
};
struct PlaybackStreet {
    double ms;
    std::vector<PlaybackObject> objects;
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
    std::vector<PlaybackStreet> street;
    std::vector<PlaybackPeer> peers;
    double duration() const { return std::max(main.duration(),reference.duration()); }
};

struct PlaybackFile {
    std::string campus,kind;
    PlaybackRecord record;
    // Only the bound map may turn this optional extension into a scene.
    std::string traffic_plan,map_hash;
    int version=4;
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
    bool begin_manual();
    bool end_manual();
    void cut_manual() { if (manual_ && recording_==Kind::Manual) manual_cut_=true; }
    bool manual() const { return manual_; }
    bool open_result();
    bool has_timed_result() const { return result_=="timed"; }
    bool has_pursuit_result() const { return result_=="pursuit"; }
    const auto& target() const { return target_; }
    JourneyPage menu(bool allow_manual=false) const;
    bool open(const std::string& id);
    void stop() { current_=nullptr; playing_=false; draft_={}; manual_cuts_.clear(); }
    // Only saved local free rides qualify. Never create a replay, result or
    // vehicle state from these visual samples. Each marker is a user's pick.
    bool can_mark_route() const;
    void edit_route(PlaybackRouteAction,MapWorldQuery&);
    struct Draft {
        std::vector<std::size_t> marks;
        bool preview=false;
        std::string note;
    };
    const Draft& draft() const { return draft_; }
    std::span<const double> manual_cuts() const { return manual_cuts_; }
    bool active() const { return current_!=nullptr; }
    void update(double dt);
    void seek(double fraction);
    void command(PlaybackCommand action);
    const Rider& rider() const { return rider_; }
    std::optional<GhostPose> ghost() const { return ghost_; }
    const std::vector<RivalPose>& opponents() const { return opponents_; }
    const PlaybackTrack& comparison() const;
    const std::string& peer_name() const;
    const auto& street() const { return street_; }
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
    enum class Kind { None, Timed, Delivery, Courier, Pursuit, Chase, Manual };
    std::string root_, campus_, revision_, warning_;
    std::set<std::string> protected_,unsaved_,versioned_;
    std::string result_,manual_file_;
    std::vector<std::string> rides_;
    bool manual_=false,manual_cut_=false;
    std::optional<Vec3> target_;
    std::optional<SkySample> shown_sky_;
    PlaybackRecord timed_, delivery_, courier_, pursuit_, manual_ride_, attempt_;
    std::array<PlaybackRecord,5> chases_;
    PlaybackFrame tail_{};
    std::vector<PlaybackRecord> imported_;
    Draft draft_;
    std::vector<double> manual_cuts_;
    Kind recording_=Kind::None;
    double last_ms_=0, interval_=112;
    bool terminal_=false;
    std::array<bool,3> missing_{};
    std::array<std::optional<PlaybackFrame>,3> last_peer_{};
    std::vector<RivalPose> opponents_;
    std::vector<PlaybackObject> street_;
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
    bool save(const PlaybackRecord& record, const char* type);
    void load(PlaybackRecord& result, const char* type);
};

} // namespace forzero
