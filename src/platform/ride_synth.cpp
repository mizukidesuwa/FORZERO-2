#include "platform/ride_synth.hpp"

#include "platform/ride_audio_targets.hpp"
#include "platform/world_sound.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <span>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace forzero {
namespace {

constexpr int kRate = 48000;
constexpr double kRideGain = 0.55;
const double kLowpassQ = std::pow(10.0, 1.0 / 20.0);

// Shared noise for tyre slip and campus cues. Airflow has its own loop.
struct Tables {
    std::array<float, 2 * kRate> noise;
    static constexpr int kPeriod = 4096;
    std::array<double, kPeriod + 1> sine;

    Tables() {
        std::uint32_t seed = 118583;
        double last = 0;
        for (float& sample : noise) {
            seed = seed * 1664525u + 1013904223u;
            const double white = seed / 2147483648.0 - 1;
            last = (last + 0.04 * white) / 1.04;
            sample = static_cast<float>(white * 0.55 + last * 1.4);
        }
        for (int i = 0; i < kPeriod; ++i) {
            sine[i] = std::sin(2 * std::numbers::pi * i / kPeriod);
        }
        sine[kPeriod] = sine[0];
    }

    // Phase in [0, 1). Also used for audio-rate filter coefficient updates.
    double sin_cycle(double phase) const {
        const double index = phase * kPeriod;
        const int i = static_cast<int>(index);
        return sine[i] + (sine[i + 1] - sine[i]) * (index - i);
    }
};

const Tables& tables() {
    static const auto data = std::make_unique<const Tables>();
    return *data;
}

// Web Audio setTargetAtTime, retaining the last target across render calls.
struct Param {
    double value;
    double target = value;
    double step = 0;

    void set(double goal, double seconds) {
        target = goal;
        step = -std::expm1(-1.0 / (kRate * seconds));
    }

    double next() {
        const double current = value;
        const double delta = target - value;
        value = std::abs(delta) < 1e-12 ? target : value + delta * step;
        return current;
    }
};

// Web Audio bandpass has unity peak gain and linear Q. Lowpass uses Q in dB
// (default 1 dB). Keep input and output history when the frequency changes.
struct Biquad {
    Param frequency;
    double band_q = 0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;

    double process(double x, const Tables& lut) {
        const double f = std::clamp(frequency.next() / kRate, 0.0, 0.5);
        const double half_sine = lut.sin_cycle(f * 0.5);
        const double cos_w = 1 - 2 * half_sine * half_sine;
        const double alpha = lut.sin_cycle(f) / (2 * (band_q ? band_q : kLowpassQ));
        const double numerator = band_q ? alpha * (x - x2)
                                        : 0.5 * (1 - cos_w) * (x + 2 * x1 + x2);
        const double y = f == 0 ? 0 : (numerator + 2 * cos_w * y1 - (1 - alpha) * y2) / (1 + alpha);
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

#include "ride_bank.inc"

constexpr int fieldRate=24000;
static_assert(std::size(chain_pcm)==56*kRate/10 && std::size(bell_pcm)==16*kRate/10);
static_assert(std::size(airflow_pcm)==85*fieldRate/10);
static_assert(std::size(leaves_pcm)==116*fieldRate/5 && std::size(nightfield_pcm)==99*fieldRate/5 &&
              std::size(streetair_pcm)==74*fieldRate/5 && std::size(waterside_pcm)==108*fieldRate/5 &&
              std::size(rainbed_pcm)==114*fieldRate/5);

// Loops are crossfaded offline. Keep fractional positions across SDL blocks.
struct Loop {
    double position = 0;
    double next(std::span<const std::uint16_t> pcm, double rate, int source_rate=16000) {
        const auto i = static_cast<std::size_t>(position);
        const auto j = i + 1 == pcm.size() ? 0 : i + 1;
        const double a = std::bit_cast<std::int16_t>(pcm[i]);
        const double b = std::bit_cast<std::int16_t>(pcm[j]);
        const double value = a + (b - a) * (position - i);
        position += rate / (kRate/source_rate);
        if (position >= pcm.size()) position -= pcm.size();
        return value / 32768;
    }
};

// Physics provides decaying peak holds, not discrete events. Trigger on a rise
// only, and let each contact finish before accepting another of the same kind.
struct Impact {
    static constexpr std::size_t takes = 3;
    std::span<const std::uint16_t> clip;
    Loop reader;
    double previous = 0, gain = 0, speed = 1;
    std::size_t take = 0;

    void update(std::span<const std::uint16_t> bank, double strength, double level, bool active) {
        if (active && clip.empty() && strength > previous + .035) {
            const auto length = bank.size() / takes;
            clip = bank.subspan(take * length, length);
            take = (take + 1) % takes;
            gain = level * strength;
            reader = {};
        }
        previous = strength;
    }

    void play(std::span<const std::uint16_t> pcm,double level,double rate=1) {
        if(!clip.empty()) return;
        clip=pcm;
        reader={};
        gain=level;
        speed=rate;
    }

    double next() {
        if (clip.empty()) return 0;
        const double before = reader.position;
        const double sample = reader.next(clip, speed) * gain;
        if (reader.position < before) clip = {};
        return sample;
    }
};

// One-shots have silent endpoints and use the same 16 -> 48 kHz reader as loops.
std::vector<float> one_shot(std::span<const std::uint16_t> pcm, double gain, int source_rate=16000) {
    Loop reader;
    std::vector<float> samples(pcm.size() * (kRate/source_rate));
    for (float& sample : samples) sample = float(gain * reader.next(pcm, 1, source_rate));
    return samples;
}

} // namespace

std::vector<float> freehub_tick(std::size_t take) {
    // Eight separate 24 ms pawl contacts. Resample once when the bank loads.
    constexpr std::size_t frames = 16000 * 24 / 1000;
    static_assert(std::size(pawls_pcm) == kFreehubTakes * frames);
    const auto pcm = std::span(pawls_pcm).subspan((take % kFreehubTakes) * frames, frames);
    return one_shot(pcm, .010);
}

std::vector<float> bicycle_bell() {
    return one_shot(bell_pcm,.10,kRate);
}

std::vector<float> splash_sound() {
    return one_shot(splash_pcm, .022);
}

// Match campusClick in FORZERO-6 src/ui/audio.js, including the shared noise source.
std::vector<float> campus_click(bool message) {
    Biquad filter{{message?310.:1480.}, message?3.:.75};
    const auto& source=tables();
    std::vector<float> samples(kRate*3/10);
    for (std::size_t i=0;i<samples.size();++i) {
        const double t=std::min(1.,i/(kRate*(message?.28:.075)));
        samples[i]=float(filter.process(source.noise[i],source)*.23*std::pow(.0001/.23,t));
    }
    return samples;
}

struct RideSynth::State {
    std::size_t cursor = 0;
    Biquad wind{{420}, .68}, slip{{350}, 1.1};
    Impact edge, landing, clutch, collision;
    int previous_gear=0, previous_impacts=0;
    bool last_motor=false, last_running=false, continuous=false, pedalling=false;
    std::size_t shift_take=0;
    Loop pads;
    Biquad mist{{1320},.68};
    Param brake_gain{0}, mist_gain{0}, overrun{0};
    Loop road, stones, grass, chain, idle, cruise, pull, airflow, scrub;
    Param rolling{1}, asphalt{0}, grit{0}, turf{0}, cadence{1}, drive{0};
    Param revs{0}, load{0}, engine{0};
    Param master{kRideGain}, wind_gain{0}, slip_gain{0}, scrub_gain{0};
    double grass_low = 0;

    void update(const RideAudioTargets& t, bool active) {
        master.set(active ? kRideGain : 0, .05);
        rolling.set(t.rolling_rate, .06);
        asphalt.set(active ? t.road_gain : 0, .034);
        grit.set(active ? t.gravel_gain : 0, .034);
        turf.set(active ? t.grass_gain : 0, .034);
        cadence.set(t.chain_rate, .07);
        drive.set(active ? t.chain_gain : 0, .045);
        engine.set(active && t.running ? 1 : 0, .045);
        overrun.set(active && t.running && !t.shifting ? t.revs*(1.-t.load) : 0,.095);
        brake_gain.set(active?t.braking*.009:0,.042);
        mist_gain.set(active?t.spray*.032:0,.05);
        // Only actual changes during a continuous ride produce mechanical events.
        // Returning from the menu, switching vehicles and rewinding are not shifts.
        if(active && continuous && last_motor==t.motorcycle) {
            constexpr auto length=180*16;
            static_assert(std::size(shift_pcm)==length*4);
            const auto shifts=std::span(shift_pcm);
            if(t.motorcycle && t.running && last_running && t.shifting && t.gear!=previous_gear) {
                const auto take=(shift_take++%2)*2+(t.gear>previous_gear);
                clutch.play(shifts.subspan(length*take,length),t.gear>previous_gear?.019:.014,t.gear>previous_gear?1.:.9);
            } else if(t.motorcycle && t.running!=last_running) {
                clutch.play(shifts.subspan(t.running?0:2*length,length),.032,.77);
            } else if(!t.motorcycle && !pedalling && t.chain_gain>.002) {
                clutch.play(shifts.subspan(length*(1+2*(shift_take++%2)),length),.006,1.42);
            }
            if(t.impacts>previous_impacts) {
                const auto hit=std::span(contact_pcm).subspan(Impact::takes*110*16);
                collision.play(hit.subspan(220*16,220*16),.064*t.closing,.83);
            }
        }
        if(t.chain_gain>.002 || t.chain_gain<.0005) pedalling=t.chain_gain>.002;
        continuous=active;
        last_motor=t.motorcycle;
        last_running=t.running;
        previous_gear=t.gear;
        previous_impacts=t.impacts;
        revs.set(t.revs, .055);
        load.set(t.load, .035);
        wind.frequency.set(t.wind_frequency * .73, .1);
        wind_gain.set(active ? t.wind_gain * .24 : 0, .09);
        slip.frequency.set(t.slip_frequency * .87, .055);
        // Replace part of the hiss only where a wheel touches pavement.
        slip_gain.set(active ? t.slip_gain * .49 - t.paved_slip_gain * .34 : 0, .055);
        scrub_gain.set(active ? t.paved_slip_gain * .31 : 0, .055);
        constexpr std::size_t bumps = Impact::takes * 110 * 16;
        static_assert(std::size(contact_pcm) == bumps + Impact::takes * 220 * 16);
        const auto contacts = std::span(contact_pcm);
        edge.update(contacts.first(bumps), t.edge_impulse, .054, active);
        landing.update(contacts.subspan(bumps), t.landing_impulse, .064, active);
    }

    double ride() {
        const double speed = rolling.next();
        const double chain_speed = cadence.next();
        const double a = asphalt.next(), g = grit.next(), h = turf.next(), c = drive.next();
        double sample = 0;
        if (a) sample += a * road.next(road_pcm, speed);
        if (g) sample += g * stones.next(stones_pcm, speed);
        if (h) {
            grass_low += .12 * (grass.next(stones_pcm, .66 * speed) - grass_low);
            sample += h * grass_low;
        }
        if (c) sample += c * 2.5 * chain.next(chain_pcm, chain_speed, kRate);
        if(const double brake=brake_gain.next()) sample+=pads.next(pads_pcm,.55+.40*speed)*brake;
        const double r = revs.next(), power = load.next(), gain = engine.next(), coast=overrun.next();
        if (gain) {
            const double moving = std::min(1., r * 4);
            const double slow = idle.next(idle_pcm, .8 + r * .83);
            const double steady = cruise.next(cruise_pcm, .64 + .88 * r);
            const double loaded = pull.next(pull_pcm, .57 + .83 * r);
            sample += gain * ((1 - moving) * slow * .026 +
                              moving * (steady * (.041 - .016 * power - .004*coast) + loaded * (.044*power+.008*coast)));
        }
        return sample;
    }
};

RideSynth::RideSynth() : state_(std::make_unique<State>()) {
    (void)tables(); // Allocate and fill the loop before the first audio buffer.
}

RideSynth::~RideSynth() = default;

void RideSynth::reset() {
    *state_ = State{};
}

void RideSynth::render(float* samples, int count, const RideAudioTargets& targets, bool active, float* separate_wind) {
    if (count <= 0) return;
    auto& s = *state_;
    const auto& lut = tables();
    s.update(targets, active);
    for (int i = 0; i < count; ++i) {
        const double noise = lut.noise[s.cursor++];
        if (s.cursor == lut.noise.size()) s.cursor = 0;
        double sample = s.ride();
        // The smoothed cutoff follows speed and drafting. Keep the loop phase
        // continuous through speed changes and separate from the tyre noise.
        const double air_gain = s.wind_gain.next();
        const double air_rate = .67 + .0004 * s.wind.frequency.value;
        const double air = air_gain ? s.airflow.next(airflow_pcm, air_rate, fieldRate) : 0;
        const double wind = (.85 * s.wind.process(air, lut) + .25 * air) * air_gain;
        sample += s.slip.process(noise, lut) * s.slip_gain.next();
        if (const double scrub = s.scrub_gain.next())
            sample += scrub * s.scrub.next(scrub_pcm, .68 + .00042 * s.slip.frequency.value);
        sample += s.edge.next() + s.landing.next() + s.clutch.next() + s.collision.next();
        if(const double mist=s.mist_gain.next()) sample+=mist*s.mist.process(noise,lut);
        const double gain=s.master.next();
        const float wind_sample=static_cast<float>(wind*gain);
        samples[i]=static_cast<float>(sample*gain);
        if(separate_wind) separate_wind[i]=wind_sample;
        else samples[i]+=wind_sample;
    }
}

namespace {
struct StereoRamp {
    audio::Ramp left, right;
    audio::Stereo goal;
    audio::Stereo next(float step=.00055f) {
        return {left.next(goal.left,step),right.next(goal.right,step)};
    }
};

struct Atmosphere {
    std::size_t index=0;
    StereoRamp level;
    std::span<const std::uint16_t> pcm;

    audio::Stereo next() {
        const auto gain=level.next(.00009f);
        if(!gain.left && !gain.right) return {};
        const std::size_t length=pcm.size()/2;
        constexpr auto stride=kRate/fieldRate;
        const auto i=index/stride,j=i+1==length?0:i+1;
        const float t=float(index%stride)/stride;
        auto linear=[&](std::size_t channel) {
            const float a=std::bit_cast<std::int16_t>(pcm[channel+i]);
            const float b=std::bit_cast<std::int16_t>(pcm[channel+j]);
            return (a+(b-a)*t)/32768.f;
        };
        if(++index==length*stride) index=0;
        return {linear(0)*gain.left,linear(length)*gain.right};
    }
};

struct PassingVehicle {
    std::uint64_t id=0;
    WorldSound::Type type{};
    StereoRamp level;
    Loop tyres, motor;
    audio::Ramp speed, pitch{1};
    float motion=0, rate=1;
    bool touched=false, playing=false;

    void aim(const WorldSound::Source& source,float headroom) {
        if(!playing) {
            *this={};
            id=source.id;
            type=source.type;
            playing=true;
            // Offset periodic content so vehicles at the same speed do not sum in phase.
            tyres.position=double(id*2777%std::size(road_pcm));
            motor.position=double(id*1327%std::size(cruise_pcm));
        }
        motion=std::clamp(source.velocity/18.f,0.f,1.f);
        rate=1+std::clamp(source.approach/340.f,-.075f,.075f);
        touched=true;
        const float reach=type==WorldSound::Type::Bicycle?24.f:55.f;
        level.goal=audio::spatial_gain(source.distance,source.lateral,3.4f,reach)*
                   (std::clamp(source.presence,0.f,1.f)*headroom);
    }
    audio::Stereo next() {
        if(!playing) return {};
        const auto gain=level.next(.0007f);
        if(!gain.left && !gain.right && !touched) {playing=false;return {};}
        const float v=speed.next(motion,.00056f), doppler=pitch.next(rate,.00056f);
        const bool cycle=type==WorldSound::Type::Bicycle;
        const double tire=tyres.next(road_pcm,(.48+v*.85)*doppler)*(cycle?.012:.017)*v;
        double drive=0;
        if(!cycle) {
            const bool bus=type==WorldSound::Type::Bus, trail=type==WorldSound::Type::Motorcycle;
            drive=motor.next(cruise_pcm,((bus?.39:trail?.69:.48)+v*(trail?.76:.45))*doppler)*
                  (bus?.016:trail?.014:.010)*(.38+.62*v);
        }
        return gain*float(drive+tire);
    }
};
} // namespace

struct WorldSynth::State {
    std::array<Atmosphere,5> field{{{0,{},leaves_pcm},{0,{},nightfield_pcm},{0,{},streetair_pcm},
                                    {0,{},waterside_pcm},{0,{},rainbed_pcm}}};
    StereoRamp self{{1},{1},audio::centre}, wind{{1},{1},audio::centre};
    std::array<PassingVehicle,WorldSound::capacity+2> vehicles{};
    std::array<float,1824> delay{}; // One quiet 38 ms reflection under a solid deck.
    std::size_t cursor=0;
    audio::Ramp cover;
    float ceiling=0;
};

WorldSynth::WorldSynth() : state_(std::make_unique<State>()) {}
WorldSynth::~WorldSynth()=default;
void WorldSynth::reset() { *state_=State{}; }

void WorldSynth::update(const WorldSound& scene) {
    auto& s=*state_;
    s.self.goal=scene.self;
    s.wind.goal=audio::spatial_gain(0,scene.air_pan*.34f)*scene.self_wind;
    s.ceiling=scene.cover;
    const float outside=1-.78f*scene.cover, dry=1-.65f*scene.rain, day=1-scene.night;
    s.field[0].level.goal=audio::centre*(.0065f*outside*dry*scene.trees*(.28f+.72f*day)*(.65f+.35f*scene.wind));
    s.field[1].level.goal=audio::centre*(.0048f*outside*dry*scene.night*scene.trees);
    s.field[2].level.goal=audio::centre*(.0045f*scene.city*(.48f+.52f*day)*(.6f+.4f*outside));
    s.field[3].level.goal=audio::spatial_gain(0,scene.shore_pan)*(.0136f*outside*scene.shore);
    s.field[4].level.goal=audio::centre*(.057f*scene.rain*outside);
    float sum=0;
    for(int i=0;i<scene.count;++i) {
        const auto& v=scene.near[i];
        const float weight=3.4f/std::max(3.4f,v.distance);
        sum+=weight*weight;
    }
    const float headroom=1/std::sqrt(std::max(1.f,sum));
    for(auto& car:s.vehicles) {car.touched=false;car.level.goal={};}
    for(int i=0;i<scene.count;++i) {
        const auto& v=scene.near[i];
        PassingVehicle* slot=nullptr;
        for(auto& car:s.vehicles) {
            if(car.playing && car.id==v.id && car.type==v.type) {slot=&car;break;}
            if(!slot && !car.playing) slot=&car;
        }
        if(slot) slot->aim(v,headroom);
    }
}

SoundLayers WorldSynth::next(float rolling) {
    auto& s=*state_;
    SoundLayers out;
    out.self=s.self.next();
    out.wind=s.wind.next();
    for(auto& bed:s.field) out.environment+=bed.next();
    for(auto& car:s.vehicles) out.others+=car.next();
    out.reflection=s.delay[s.cursor]*s.cover.next(s.ceiling,.00028f)*.17f;
    s.delay[s.cursor]=rolling;
    if(++s.cursor==s.delay.size()) s.cursor=0;
    return out;
}

} // namespace forzero
