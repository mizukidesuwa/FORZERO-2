#include "platform/audio_engine.hpp"
#include "platform/ride_audio_targets.hpp"
#include "platform/ride_tones.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
using Samples = std::vector<float>;

static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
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
        require(argc == 2, "Expected test output directory");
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
        constexpr int lengths[] = {1152, 11520, 24000, 10800, 4800, 24000, 11760, 8640, 6336, 9120, 17040, 10800};
        static_assert(std::size(lengths) == SoundCount);
        for (int i = 0; i < SoundCount; ++i) {
            const auto expected = ride_tone(sound_slots[i].key);
            require(expected.size() == lengths[i] && peak(expected) > .001f, "Unexpected tone");
            audio.preview_sound(i);
            require(render(audio, rider, lengths[i], false, 137) == expected, "Preview differs from source tone");
        }
        audio.play_finish(true);
        require(render(audio, rider, 24000, false) == ride_tone("finish"), "PB tone");
        audio.play_gate();
        require(render(audio, rider, 11520, false) == ride_tone("checkpoint"), "Gate tone");
        write_wav(dir / "checkpoint.wav", Samples(480, .25f));
        require(audio.reload_custom_wavs(dir.string()) == 1, "Custom checkpoint");
        audio.set_use_custom_wavs(true);
        audio.play_gate();
        require(peak(render(audio, rider, 480, false)) == .25f, "Custom override");
        {
            const auto bank=dir/"custom";
            auto wave=dir/"source.wav";
            write_wav(wave,Samples(960,.125f));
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
        auto tail = render(audio, rider, 48000, false);
        require(peak(tail) > 0 && std::abs(tail.back()) < 1e-7f, "Pause fade");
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
