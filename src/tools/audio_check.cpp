#include "core/json.hpp"
#include "platform/audio_engine.hpp"
#include "platform/ride_audio_targets.hpp"
#include "platform/ride_tones.hpp"
#include "platform/sdl_file.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs=std::filesystem;
using Samples = std::vector<float>;

static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// Fixed samples cover the two vehicles, contact transitions and control thresholds.
static void check_targets(const std::string& path) {
    std::array<int, 2> counts{};
    for_each_jsonl_line(path, [&](JsonValue&& row, std::size_t line) {
        const auto& sample = row.at("sample");
        Rider rider;
        rider.vehicle = parse_vehicle_id(sample.at("vehicle").as_string());
        rider.speed = sample.at("speed").as_number();
        rider.surface_kind = sample.string_or("surfaceKind", "paved");
        rider.roughness = sample.number_or("roughness", 0);
        rider.throttle = sample.number_or("throttle", 0);
        rider.brake = sample.number_or("brake", 0);
        rider.slip = sample.number_or("slip", 0);
        rider.dynamic_load = sample.number_or("dynamicLoad", 0);
        rider.grip_load = sample.number_or("gripLoad", 0);
        rider.landing_impulse = sample.number_or("landingImpulse", 0);
        rider.contact_impulse = sample.number_or("contactImpulse", 0);
        rider.rpm = sample.at("rpm").as_number();
        rider.skill_force = sample.number_or("skillForce", 1);
        rider.regen_drag = sample.number_or("regenDrag", 0);
        if (const auto* c = sample.find("terrainContact")) {
            rider.has_terrain_contact = true;
            auto& contact = rider.terrain_contact;
            contact.front = c->at("front").as_bool();
            contact.rear = c->at("rear").as_bool();
            if (c->has("frontSurface")) contact.front_surface = c->at("frontSurface").as_string();
            if (c->has("rearSurface")) contact.rear_surface = c->at("rearSurface").as_string();
        }
        const auto t = ride_audio_targets(rider);
        ++counts[rider.vehicle == VehicleId::Bike ? 0 : 1];
        const std::array actual{
            t.wind_gain, t.wind_frequency, t.surface_gain, t.surface_frequency,
            t.grain_rate, t.grain_depth, t.slip_gain, t.slip_frequency,
            t.thump, t.thump_frequency, t.landing_noise, t.motor_gain,
            t.motor_frequency, t.freewheel_rate,
        };
        const auto& expected = row.at("targets").as_array();
        require(actual.size() == expected.size(), "Wrong number of audio target fields");
        for (std::size_t i = 0; i < actual.size(); ++i) {
            if (!(std::abs(actual[i] - expected[i].as_number()) < 1e-12)) {
                throw std::runtime_error("Audio target mismatch at line " + std::to_string(line) +
                                         " field " + std::to_string(i));
            }
        }
    });
    require(counts[0] == 25 && counts[1] == 25, "Incomplete audio target samples");
    std::cout << "[PASS] 50 bike/trail samples, 14 audio targets each, error < 1e-12\n";
}

static void write_wav(const std::filesystem::path& path, const Samples& samples) {
    std::ofstream out(path, std::ios::binary);
    auto word = [&](unsigned n, int bytes = 4) {
        for (int i = 0; i < bytes; ++i) out.put(static_cast<char>((n >> (8 * i)) & 255));
    };
    out.write("RIFF", 4);
    word(36 + samples.size() * 2);
    out.write("WAVEfmt ", 8);
    word(16); word(1, 2); word(1, 2); word(48000); word(96000); word(2, 2); word(16, 2);
    out.write("data", 4);
    word(samples.size() * 2);
    for (float v : samples) {
        require(std::isfinite(v) && std::abs(v) <= 1, "Invalid PCM");
        word(static_cast<unsigned>(std::lround(v * 32767)), 2);
    }
    require(bool(out.flush()), "Cannot write audio sample");
}

static Samples render(AudioEngine& audio, const Rider& rider, int frames, bool active, int block = 800) {
    Samples out(frames);
    for (int pos = 0; pos < frames; pos += block)
        audio.mix(std::span(out).subspan(pos, std::min(block, frames - pos)), rider, active);
    return out;
}

static float peak(const Samples& samples) {
    float result = 0;
    for (float sample : samples) {
        require(std::isfinite(sample), "Invalid mixer output");
        result = std::max(result, std::abs(sample));
    }
    return result;
}

int main(int argc, char** argv) {
    try {
        require(argc == 3, "Expected test output directory and targets.jsonl");
        check_targets(argv[2]);
        {
            audio::OutputStage stage;
            auto quiet=ios_playback(stage,{.01f,-.02f},{.01f,0},1,false);
            require(quiet.left==.08f && quiet.right==-.08f,"iOS quiet playback gain");
            auto loud=ios_playback(stage,{1,-.5f},{},1,true);
            require(std::abs(loud.left-.84f)<1e-6f && loud.right==-.5f*loud.left,"iOS linked peak ceiling");
            auto silent=ios_playback(stage,{1,1},{1,1},0,true);
            require(!silent.left && !silent.right,"iOS master zero");
        }
        const std::filesystem::path dir(argv[1]);
        std::filesystem::create_directories(dir);
        Rider rider{};
        rider.speed=12;
        const auto solo=ride_audio_targets(rider);
        rider.draft_charge=1;
        const auto wake=ride_audio_targets(rider);
        require(std::abs(wake.wind_gain-solo.wind_gain*1.34)<1e-14 &&
                std::abs(wake.wind_frequency-solo.wind_frequency*.62)<1e-10, "Draft response");
        rider={};
        AudioEngine audio;
        audio.init(false, dir.string());
        audio.set_use_custom_wavs(false);
        for(bool message:{false,true}) {
            audio.play_campus(message);
            auto impact=render(audio,rider,14400,false,137);
            require(peak(impact)>.001f && impact==campus_click(message),"Campus impact timing");
            require(peak(render(audio,rider,2400,false))==0,"Campus impact tail");
        }
        constexpr int lengths[] = {1152, 11520, 24000, 10800, 4800, 24000, 76800, 8640, 24000, 9120, 17040, 10800};
        static_assert(std::size(lengths) == SoundCount);
        for (int i = 0; i < SoundCount; ++i) {
            const auto expected = ride_tone(sound_slots[i].key);
            require(expected.size() == lengths[i] && peak(expected) > .001f, "Unexpected tone");
            audio.preview_sound(i);
            require(render(audio, rider, lengths[i], false, 137) == expected, "Preview differs from source tone");
        }
        audio.play_finish(true);
        require(render(audio, rider, 24000, false) == ride_tone("best"), "PB tone");
        audio.play_gate();
        require(render(audio, rider, 11520, false) == ride_tone("checkpoint"), "Gate tone");
        write_wav(dir / "checkpoint.wav", Samples(480, .25f));
        require(audio.reload_custom_wavs(dir.string()) == 1, "Custom checkpoint");
        audio.set_use_custom_wavs(true);
        audio.play_gate();
        require(peak(render(audio, rider, 480, false)) == .25f, "Custom override");
        {
            const auto bank=dir/("custom-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            const auto wave=fs::proximate(dir)/u8"音效 source.wav";
            write_wav(wave,Samples(960,.125f));
            const auto resolved=path_from_utf8(sdl_file::absolute_utf8(wave));
            require(resolved.is_absolute() && fs::equivalent(resolved,wave),"SDL path lost the local WAV");
            AudioEngine::install_wav(SoundSlot::Gate,wave,bank);
            AudioEngine user;
            user.init(false,dir.string(),bank);
            user.play_gate();
            require(peak(render(user,rider,960,false))==.125f,"player clip must take priority");
            std::ofstream(wave,std::ios::trunc)<<"invalid";
            bool rejected=false;
            try {AudioEngine::install_wav(SoundSlot::Gate,wave,bank);}
            catch(const std::exception&){rejected=true;}
            require(rejected,"corrupt sound accepted");
            user.reload_custom_wavs();
            user.play_gate();
            require(peak(render(user,rider,960,false))==.125f,"invalid import changed installed audio");
            write_wav(wave,Samples(960,.375f));
            rejected=false;
            try {AudioEngine::install_wav(SoundSlot::Gate,wave,bank);}
            catch(const std::exception&){rejected=true;}
            require(rejected,"unconfirmed replacement");
            AudioEngine::install_wav(SoundSlot::Gate,wave,bank,true);
            user.reload_custom_wavs();
            require(user.sources()[Gate]==SoundSource::Player,"replacement not detected");
            user.play_gate();
            require(peak(render(user,rider,960,false))==.375f,"replacement ignored");
            AudioEngine::retire_wav(Gate,bank);
            user.reload_custom_wavs();
            require(user.sources()[Gate]==SoundSource::Pack && fs::exists(wave) && !fs::exists(bank/"gate.wav") &&
                std::distance(fs::directory_iterator(bank/"removed"),fs::directory_iterator{})==2,"personal copies or source lost");
            user.play_gate();
            require(peak(render(user,rider,960,false))==.25f,"pack fallback");
        }
        {
            const auto bank=dir/("scope-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            fs::create_directories(bank/"bike");
            write_wav(bank/"checkpoint.wav",Samples(400,.125f));
            write_wav(bank/"bike/gate.wav",Samples(400,.0625f));
            AudioEngine scoped;
            scoped.init(false,dir.string(),bank);
            auto hear=[&](int scope) {
                scoped.preview_sound(Gate,scope);
                return peak(render(scoped,rider,400,false));
            };
            require(hear(0)==.125f && hear(1)==.0625f && hear(2)==.125f,"scoped precedence and legacy alias");
            AudioSettings settings;
            settings.slots[1][Gate].volume=50;
            settings.slots[0][Gate].mode=SlotMode::Silent;
            scoped.apply_settings(settings);
            require(hear(0)==0 && hear(1)==.03125f && hear(2)==0,"per-vehicle trim and inheritance");
            require(!scoped.preview_sound(Gate,2),"preview should report inherited mute");
            settings.slots[1][Gate]={SlotMode::Original,-1};
            scoped.apply_settings(settings);
            scoped.preview_sound(Gate,1);
            require(render(scoped,rider,11520,false)==ride_tone("checkpoint"),"force original");
            AudioEngine::retire_wav(Gate,bank/"bike");
            scoped.apply_settings({});
            scoped.reload_custom_wavs();
            require(hear(1)==.125f && fs::exists(bank/"checkpoint.wav"),"scoped removal affected global");
            AudioEngine::retire_wav(Gate,bank);
            scoped.reload_custom_wavs();
            require(hear(1)==.25f && fs::exists(dir/"checkpoint.wav"),"global removal affected pack");
            const auto pack=bank/u8"铃声.zip";
            write_wav(bank/"checkpoint.wav",Samples(400,.125f));
            write_wav(bank/"bell.wav",Samples(400,.19f));
            AudioEngine::export_pack(bank,pack);
            const auto bike=bank/"bike";
            auto one=AudioEngine::install_pack(pack,bike,Gate);
            require(one[Gate] && !one[Bell] && !fs::exists(bike/"bell.wav"),"partial pack import");
            write_wav(bike/"gate.wav",Samples(400,.0625f));
            auto all=AudioEngine::install_pack(pack,bike);
            scoped.reload_custom_wavs();
            require(all[Gate] && all[Bell] && hear(1)==.125f && fs::exists(bike/"bell.wav") &&
                    fs::exists(bank/"checkpoint.wav") && !fs::is_empty(bike/"removed"),"pack export / scoped import");
            for(int item:{int(Hazard),-1}) {
                if(item<0) std::ofstream(pack,std::ios::trunc)<<"broken";
                bool refused=false;
                try {AudioEngine::install_pack(pack,bike,item);}
                catch(const std::exception&){refused=true;}
                scoped.reload_custom_wavs();
                require(refused && hear(1)==.125f,"invalid or missing pack slot changed audio");
            }
        }
        {
            AudioSettings levels;
            levels.gains.fill(0);
            AudioEngine channels;
            channels.init(false);
            channels.apply_settings(levels);
            Rider state;
            state.speed=13;
            channels.play_gate();
            channels.play_campus(false);
            require(peak(render(channels,state,4800,true))==0,"bus leak");
            levels.gains[int(AudioBus::Wind)]=80;
            channels.apply_settings(levels);
            require(peak(render(channels,state,4800,true))>0,"independent wind");
            channels.set_muted(true);
            std::array<audio::Stereo,256> stereo;
            channels.mix_stereo(stereo,state,true);
            for(auto frame:stereo) require(!frame.left && !frame.right,"stereo mute");
            channels.set_muted(false);
            levels.gains.fill(0);
            levels.gains[int(AudioBus::Race)]=50;
            channels.apply_settings(levels);
            for(int i=0;i<100;++i) channels.play_gate();
            auto half=ride_tone("checkpoint");
            for(auto& x:half) x*=.5f;
            require(render(channels,state,int(half.size()),true)==half,"burst suppression / race gain");
        }
        {
            WorldSound world;
            AudioEngine engine;
            std::array<audio::Stereo,2048> pcm;
            auto power=[&] {
                engine.set_world(world);
                engine.mix_stereo(pcm,rider,true);
                audio::Stereo energy;
                for(auto s:pcm) {energy.left+=s.left*s.left;energy.right+=s.right*s.right;}
                return energy;
            };
            auto empty=power();
            require(empty.left==0 && empty.right==0,"world without data");
            world.add({42,WorldSound::Type::Car,2,-1,14,4,1});
            auto left=power();
            require(left.left>left.right && left.right>0,"left moving source");
            world.near[0].lateral=1;
            for(int i=0;i<8;++i) power();
            auto right=power();
            require(right.right>right.left,"passing to the right");
            for(unsigned i=1;i<=90;++i) world.add({i,WorldSound::Type::Car,float(i),0,12,0,1});
            require(world.count==WorldSound::capacity && world.near.back().distance<=6,"vehicle cap");
            world={};
            world.rain=1;
            engine.set_muted(true);
            engine.set_muted(false);
            auto rain=power();
            require(rain.left>0 && rain.right>0 && rain.left!=rain.right,"stereo rain");
            AudioSettings silent;
            silent.gains[int(AudioBus::Ambient)]=0;
            engine.apply_settings(silent);
            engine.set_muted(true);
            engine.set_muted(false);
            require(power().left==0,"ambient mute");
        }
        audio.set_use_custom_wavs(false);
        rider.speed = 12;
        rider.vehicle = VehicleId::Bike;
        rider.surface_kind = "gravel";
        audio.set_muted(true);
        require(peak(render(audio, rider, 4800, true)) == 0, "Mute");
        audio.set_muted(false);
        auto coasting = render(audio, rider, 48000, true, 137);
        audio.set_muted(true);
        audio.set_muted(false);
        require(coasting == render(audio, rider, 48000, true), "Mixer depends on frame boundaries");
        require(peak(coasting) > .001f, "Silent bicycle");
        {
            // A custom single-sample pulse must replace every built-in pawl, including
            // after the sequence wraps. Compare with the same continuous ride layers.
            const auto bank = dir / "hub";
            std::filesystem::create_directories(bank);
            write_wav(bank / sound_slots[Freehub].file, Samples(1, .25f));
            write_wav(bank / sound_slots[Splash].file, Samples(480, .125f));
            AudioEngine custom;
            custom.init(false, bank.string());
            auto pulses = render(custom, rider, 48000, true, 137);
            Samples bed(pulses.size());
            RideSynth synth;
            const auto targets = ride_audio_targets(rider);
            synth.render(bed.data(), static_cast<int>(bed.size()), targets, true);
            int hits = 0;
            for (std::size_t i = 0; i < bed.size(); ++i) {
                if (pulses[i] == bed[i]) continue;
                require(pulses[i] == bed[i] + .25f, "Built-in pawl leaked into custom audio");
                ++hits;
            }
            require(hits == static_cast<int>(targets.freewheel_rate), "Custom freehub cadence");
            custom.set_muted(true);
            custom.set_use_custom_wavs(false);
            custom.set_muted(false);
            require(render(custom, rider, 48000, true) == coasting, "Original freehub restore");
            custom.set_muted(true);
            custom.set_use_custom_wavs(true);
            custom.set_muted(false);
            custom.play(Splash);
            require(peak(render(custom, rider, 480, false)) == .125f, "Custom splash");
        }
        auto tail = render(audio, rider, 48000, false);
        require(peak(tail) > 0 && std::abs(tail.back()) < 1e-7f, "Pause fade");
        // A held physics impulse must not restart the recording every mix block.
        for (bool landing : {false, true}) {
            Rider hit{};
            hit.contact_impulse = .6;
            if (landing) hit.landing_impulse = hit.contact_impulse;
            AudioEngine one, split;
            const auto impact = render(one, hit, 24000, true, 24000);
            require(peak(impact) > 0 && impact == render(split, hit, 24000, true, 137),
                    "Impact depends on block boundaries");
            require(peak(render(split, hit, 2400, true)) == 0, "Held contact replayed");
            hit.contact_impulse = hit.landing_impulse = 0;
            render(split, hit, 800, true);
            hit.contact_impulse = .6;
            if (landing) hit.landing_impulse = hit.contact_impulse;
            require(peak(render(split, hit, 4800, true)) > 0, "New impact missing");
            split.set_muted(true);
            split.set_muted(false);
            require(render(split, hit, 24000, true) == impact, "Impact reset");
        }
        // Compare sustained ride layers without menu tones, gates or other one-shots.
        auto audition = [](Rider state) {
            AudioEngine mixer;
            mixer.set_use_custom_wavs(false);
            return render(mixer, state, 48000, true, 137);
        };
        auto rms = [](const Samples& pcm) {
            double energy = 0;
            for (float x : pcm) energy += x * x;
            return std::sqrt(energy / pcm.size());
        };
        Rider test{};
        test.vehicle = VehicleId::Bike;
        test.speed = 12;
        test.throttle = 1;
        const auto road = audition(test);
        require(rms(road) > .001 && rms(road) < .004, "Asphalt mix");
        test.cadence = 90;
        require(audition(test) != road, "Missing pedal detail");
        test.cadence = 0;
        test.surface_kind = "gravel";
        const auto gravel = audition(test);
        require(rms(gravel) > rms(road) && rms(gravel) < .007, "Gravel mix");
        test.surface_kind = "grass";
        const auto grass = audition(test);
        require(grass != gravel && grass != road, "Grass mix");
        test.has_terrain_contact = true;
        test.terrain_contact.front = test.terrain_contact.rear = false;
        const auto air = ride_audio_targets(test);
        require(!air.road_gain && !air.grass_gain && !air.gravel_gain, "Airborne tyre noise");
        {
            auto skid = test;
            skid.slip = 1;
            auto& contact = skid.terrain_contact;
            contact.front_surface = contact.rear_surface = "paved";
            require(!ride_audio_targets(skid).paved_slip_gain, "Airborne rubber scrub");
            contact.front = contact.rear = true;
            const auto paved = ride_audio_targets(skid);
            require(paved.slip_gain > 0 && paved.paved_slip_gain == paved.slip_gain, "Paved skid");
            contact.front_surface = "gravel";
            require(ride_audio_targets(skid).paved_slip_gain == paved.slip_gain * .5, "Mixed skid");
            contact.rear_surface = "grass";
            const auto loose = ride_audio_targets(skid);
            require(loose.slip_gain == paved.slip_gain && !loose.paved_slip_gain, "Loose skid");
        }
        test.vehicle = VehicleId::Trail;
        test.speed = test.rpm = 0;
        require(peak(audition(test)) == 0, "Stopped motor");
        test.rpm = TrailDrive::idle_rpm;
        require(rms(audition(test)) > .001, "Silent idle");
        test.rpm = 6500;
        const auto loaded = rms(audition(test));
        test.throttle = 0;
        require(loaded < .007 && loaded > rms(audition(test)), "Engine load mix");
        Samples demo;
        auto append = [&](int frames, bool active = true) {
            auto part = render(audio, rider, frames, active);
            demo.insert(demo.end(), part.begin(), part.end());
        };
        audio.play_countdown(false);
        append(24000, false);
        audio.play_countdown(true);
        rider.throttle = 1;
        rider.surface_kind = "paved";
        append(72000);
        rider.throttle = 0;
        append(72000);
        rider.surface_kind = "gravel";
        append(48000);
        rider.slip = .8;
        append(24000);
        rider.slip = 0;
        audio.play_gate();
        append(36000);
        rider.vehicle = VehicleId::Trail;
        rider.surface_kind = "paved";
        rider.throttle = .85;
        for (int i = 0; i < 120; ++i) {
            rider.rpm = 1500 + 60 * i;
            append(800);
        }
        audio.play_finish(false);
        append(48000, false);
        require(peak(demo) < 1.f, "Clipped demo");
        write_wav(dir / "ride.wav", demo);
        std::cout << "[PASS] 12 slots, custom WAV, mute, block timing, fade and demo peak=" << peak(demo) << "\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        return 1;
    }
}
