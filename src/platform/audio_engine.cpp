#include "platform/audio_engine.hpp"
#include "platform/ride_audio_targets.hpp"
#include "platform/ride_tones.hpp"
#include "platform/sdl_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <chrono>

namespace fs = std::filesystem;

namespace forzero {

namespace {

constexpr int kSampleRate = 48000;
constexpr float map_ambient_gain=.04f;
} // namespace

AudioEngine::~AudioEngine() {
    shutdown();
}

void AudioEngine::ensure_default_clips() {
    if (!default_clips_[0].samples.empty()) return;
    for (int i = 0; i < kSlotCount; ++i)
        default_clips_[i].samples = ride_tone(sound_slots[i].key);
    for (std::size_t i = 0; i < freehub_alternates_.size(); ++i)
        freehub_alternates_[i].samples = freehub_tick(i + 1);
}

bool AudioEngine::load_wav_file(const fs::path& path, SoundClip& out) {
    std::error_code ec;
    if(!fs::is_regular_file(fs::symlink_status(path,ec)) || fs::file_size(path,ec)>16*1024*1024) return false;
    SDL_AudioSpec src_spec{};
    Uint8* wav_buf = nullptr;
    Uint32 wav_len = 0;
    if (!sdl_file::load_wav(path, &src_spec, &wav_buf, &wav_len))
        return false;
    const auto frame_bytes=SDL_AUDIO_FRAMESIZE(src_spec);
    if(src_spec.channels<1 || src_spec.channels>8 || src_spec.freq<4000 || src_spec.freq>384000 ||
       frame_bytes<=0 || !wav_len || wav_len%frame_bytes ||
       wav_len>std::uint64_t(frame_bytes)*src_spec.freq*30) {
        SDL_free(wav_buf);
        return false;
    }
    SDL_AudioSpec dst_spec{SDL_AUDIO_F32, 1, kSampleRate};
    Uint8* dst_buf = nullptr;
    int dst_len = 0;
    const bool ok = SDL_ConvertAudioSamples(&src_spec, wav_buf, static_cast<int>(wav_len), &dst_spec, &dst_buf, &dst_len);
    SDL_free(wav_buf);
    if (!ok || !dst_buf || dst_len <= 0) {
        if (dst_buf) SDL_free(dst_buf);
        return false;
    }
    const std::size_t count = static_cast<std::size_t>(dst_len) / sizeof(float);
    out.samples.resize(count);
    std::memcpy(out.samples.data(), dst_buf, count * sizeof(float));
    SDL_free(dst_buf);
    for(auto& sample:out.samples) {
        if(!std::isfinite(sample)) {out.samples.clear();return false;}
        sample=std::clamp(sample,-1.f,1.f);
    }
    return true;
}

// Keep both spellings of the first-generation gate slot readable and recoverable.
fs::path AudioEngine::wav_target(const fs::path& folder,int slot) {
    const auto file=folder/sound_slots[slot].file;
    if(slot==Gate) {
        std::error_code ec;
        if(!fs::exists(fs::symlink_status(file,ec)) &&
           fs::is_regular_file(fs::symlink_status(folder/"checkpoint.wav",ec)))
            return folder/"checkpoint.wav";
    }
    return file;
}

// A player may have placed a WAV in the profile manually. Keep a recoverable
// copy on replacement or removal. Never operate on an asset pack or a link.
fs::path AudioEngine::keep_previous(const fs::path& target) {
    if (!fs::is_regular_file(fs::symlink_status(target)))
        throw std::runtime_error("找不到原音效副本，请重新扫描");
    const auto archive=target.parent_path()/"removed";
    fs::create_directories(archive);
    if (!fs::is_directory(fs::symlink_status(archive)))
        throw std::runtime_error("无法保留旧副本，音效未更改");
    return archive/(std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+"-"+target.filename().string());
}

void AudioEngine::retire_wav(int slot, const fs::path& player_audio) {
    if (slot<0 || slot>=kSlotCount || player_audio.empty() || !fs::is_directory(fs::symlink_status(player_audio)))
        throw std::runtime_error("音效目录不可用");
    const auto target=wav_target(player_audio,slot);
    const auto archived=keep_previous(target);
    if (fs::exists(archived)) throw std::runtime_error("无法保留旧副本，音效未更改");
    fs::rename(target,archived);
}

void AudioEngine::install_wav(int slot,const fs::path& source,const fs::path& player_audio,bool replace) {
    SoundClip decoded;
    if(slot<0 || slot>=kSlotCount || player_audio.empty() || !load_wav_file(source,decoded))
        throw std::runtime_error("请选择 30 秒以内的 WAV 音效");
    fs::create_directories(player_audio);
    if(!fs::is_directory(fs::symlink_status(player_audio))) throw std::runtime_error("音效目录不可用");
    const auto target=wav_target(player_audio,slot);
    if(fs::exists(fs::symlink_status(target))) {
        if(!replace) throw std::runtime_error("此音效已有副本，请重新扫描后确认替换");
        fs::copy_file(target,keep_previous(target),fs::copy_options::none);
    }
    auto temp=target;
    temp+="."+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".tmp";
    fs::copy_file(source,temp,fs::copy_options::none);
    std::error_code ec;
    fs::rename(temp,target,ec);
    if(ec) {
        fs::remove(temp,ec);
        throw std::runtime_error("音效未更改，请检查存储空间");
    }
}

fs::path AudioEngine::scope_path(const fs::path& base,int scope) {
    if(base.empty() || scope<0 || scope>=scope_count) return {};
    std::error_code ec;
    const auto info=fs::symlink_status(base,ec);
    if(info.type()!=fs::file_type::not_found && !fs::is_directory(info)) return {};
    return scope ? base/scope_keys[scope] : base;
}

int AudioEngine::reload_custom_wavs(const std::string& wav_dir) {
    ensure_default_clips();
    if (!wav_dir.empty()) wav_dir_ = wav_dir;
    voices_.clear();
    voices_.reserve(24);
    const fs::path base(wav_dir_);
    for(int scope=0;scope<scope_count;++scope) {
        const auto player=scope_path(player_audio_,scope);
        std::error_code ec;
        const bool list=!player.empty() && fs::is_directory(fs::symlink_status(player,ec));
        for(int slot=0;slot<kSlotCount;++slot) {
            auto& clip=custom_clips_[scope][slot];
            clip={};
            auto& source=sources_[scope][slot];
            source=SoundSource::Original;
            if(list) {
                const auto path=wav_target(player,slot);
                if(fs::is_regular_file(fs::symlink_status(path,ec))) {
                    if(load_wav_file(path,clip)) {
                        source=SoundSource::Player;
                        continue;
                    }
                    source=SoundSource::Unreadable;
                }
            }
            if(!scope && !base.empty() && (load_wav_file(base/sound_slots[slot].file,clip) ||
               (slot==kSlotGate && load_wav_file(base/"checkpoint.wav",clip))) &&
               source!=SoundSource::Unreadable) source=SoundSource::Pack;
        }
    }
    return custom_wav_count();
}

int AudioEngine::custom_wav_count(int scope) const {
    const auto& bank=custom_clips_[std::clamp(scope,0,scope_count-1)];
    return int(std::count_if(bank.begin(),bank.end(),[](const auto& clip){return !clip.samples.empty();}));
}

bool AudioEngine::has_custom_wav(int slot) const {
    return slot>=0 && slot<kSlotCount && !custom_clips_[0][slot].samples.empty();
}

const char* AudioEngine::preview_slot_label(int slot) {
    return sound_slots[std::clamp(slot, 0, kSlotCount - 1)].name;
}

void AudioEngine::set_use_custom_wavs(bool enabled) {
    if(enabled!=use_custom_wavs_) voices_.clear();
    use_custom_wavs_=enabled;
}

void AudioEngine::apply_settings(const AudioSettings& next) {
    if(settings_.slots!=next.slots) voices_.clear();
    if(settings_.map_ambient!=next.map_ambient && !ambient_path_.empty()) {
        if(next.map_ambient) ambient_.play(ambient_path_,0,map_ambient_gain,true);
        else ambient_.stop();
    }
    settings_=next;
}

void AudioEngine::set_map_ambient(std::string_view id,const fs::path& assets,bool offline) {
    ambient_.offline(offline);
    ambient_path_=id=="ripples"?assets/"ripples.mp3":fs::path{};
    if(settings_.map_ambient && !ambient_path_.empty()) ambient_.play(ambient_path_,0,map_ambient_gain,true);
    else ambient_.stop();
}

SlotSetting AudioEngine::effective_slot(int slot,int scope) const {
    if(slot<0 || slot>=kSlotCount || scope<0 || scope>=scope_count) return {SlotMode::Silent,0};
    auto value=settings_.slots[scope][slot];
    if(scope && value.mode==SlotMode::Auto && (!use_custom_wavs_ || custom_clips_[scope][slot].samples.empty())) {
        const auto& parent=settings_.slots[0][slot];
        value.mode=parent.mode;
        if(value.volume<0) value.volume=parent.volume;
    }
    return value;
}

void AudioEngine::trigger(int slot,int scope,bool preview,std::size_t take,std::size_t delay) {
    const auto [mode,trim]=effective_slot(slot,scope);
    if(mode==SlotMode::Silent || trim==0) return;
    const auto& bank=custom_clips_[custom_clips_[scope][slot].samples.empty()?0:scope];
    const SoundClip* clip=&default_clips_[slot];
    if(mode==SlotMode::Auto && use_custom_wavs_ && !bank[slot].samples.empty())
        clip=&bank[slot];
    else if(slot==PersonalBest && mode==SlotMode::Auto && use_custom_wavs_ &&
            (!custom_clips_[scope][Finish].samples.empty() || has_custom_wav(Finish))) {
        // Existing finish.wav packs also supply the record cue when pb.wav is absent.
        const auto& finish=custom_clips_[scope][Finish];
        clip=finish.samples.empty()?&custom_clips_[0][Finish]:&finish;
    } else if(slot==kSlotFreehub && take) clip=&freehub_alternates_[take-1];
    const auto bus=sound_bus(slot);
    push_voice(*clip,slot,bus,trim<0?1.f:.01f*trim,delay,
               !preview && slot==kSlotFreehub,!preview && bus==AudioBus::Race);
}

void AudioEngine::silence() {
    voices_.clear();
    freehub_phase_ = 0.;
    freehub_take_ = 0;
    synth_.reset();
    surroundings_.reset();
    start_mix_=true;
    output_stage_={};
    if (stream_) SDL_ClearAudioStream(stream_);
}

void AudioEngine::set_muted(bool muted) {
    if (muted && !muted_) silence();
    muted_ = muted;
}

void AudioEngine::set_volume(float vol01) {
    if (vol01 <= 0 && master_volume_ > 0) silence();
    master_volume_ = std::clamp(vol01, 0.0f, 1.0f);
}

bool AudioEngine::init(bool enabled, const std::string& wav_dir,const fs::path& player_audio) {
    player_audio_=player_audio;
    wav_dir_ = wav_dir;
    ensure_default_clips();
    reload_custom_wavs(wav_dir);
    if (!enabled) return false;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        return false;
    }
    audio_inited_ = true;

    mix_buf_.reserve(kSampleRate/20);
    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kSampleRate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_inited_ = false;
        return false;
    }
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void AudioEngine::shutdown() {
    music_.close();
    ambient_.close();
    ambient_path_.clear();
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    if (audio_inited_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_inited_ = false;
    }
    voices_.clear();
}

void AudioEngine::push_voice(const SoundClip& clip,int slot,AudioBus bus,float gain,
                             std::size_t delay,bool riding,bool priority) {
    if(muted_ || master_volume_<=0 || !settings_.gains[int(bus)] || clip.samples.empty() || gain<=0) return;
    // Long custom clips must not stack indefinitely at hub cadence or under key repeat.
    int matches=0;
    const std::size_t gap=riding?0:slot==Hazard?12000:slot==Ping?3840:1440;
    for(const auto& v:voices_) {
        if(v.slot!=slot) continue;
        if(v.cursor+delay<gap || ++matches>=2) return;
    }
    if(voices_.size()>=24) return;
    voices_.push_back({&clip,0,delay,slot,bus,gain,riding,priority});
}

bool AudioEngine::preview_sound(int slot,int scope) {
    ensure_default_clips();
    voices_.clear();
    trigger(slot,scope,true);
    return !voices_.empty();
}

void AudioEngine::play(SoundSlot slot) {
    ensure_default_clips();
    trigger(slot,vehicle_scope_);
}

void AudioEngine::play_campus(bool message) {
    static const SoundClip clips[]={{campus_click(false)},{campus_click(true)}};
    push_voice(clips[message],-1-int(message),AudioBus::Interface,1,0,false,false);
}

void AudioEngine::play_countdown(bool is_go) {
    play(is_go ? SoundSlot::Go : SoundSlot::Countdown);
}

void AudioEngine::play_gate() {
    play(SoundSlot::Gate);
}

void AudioEngine::play_finish(bool is_new_pb) {
    play(is_new_pb ? SoundSlot::PersonalBest : SoundSlot::Finish);
}

void AudioEngine::mix(std::span<float> output, const Rider& rider, bool active) {
    std::array<audio::Stereo,512> block;
    while(!output.empty()) {
        const auto n=std::min(output.size(),block.size());
        mix_stereo(std::span(block).first(n),rider,active);
        for(std::size_t i=0;i<n;++i) output[i]=(block[i].left+block[i].right)*.5f;
        output=output.subspan(n);
    }
}

void AudioEngine::mix_stereo(std::span<audio::Stereo> output, const Rider& rider, bool active) {
    if (muted_ || master_volume_ <= 0) {
        std::fill(output.begin(), output.end(), audio::Stereo{});
        return;
    }
    select_vehicle(rider.vehicle==VehicleId::Trail);
    auto targets=ride_audio_targets(rider);
    if(active) targets.spray=std::max(targets.spray,world_.wet*std::min(1.,targets.road_gain/.03)*.41);
    surroundings_.update(world_);
    if(start_mix_) {
        master_gain_.value=master_volume_;
        for(int i=0;i<bus_count;++i) bus_gains_[i].value=settings_.level(AudioBus(i));
        start_mix_=false;
    }
    if(!active || !targets.freewheel_rate) freehub_phase_=0;
    constexpr std::size_t frames=512;
    std::array<float,frames> vehicle,wind;
    std::array<audio::Stereo,frames> score,ambience;
    const bool hear_map=active && settings_.map_ambient && !ambient_path_.empty();
    while(!output.empty()) {
        const auto n=std::min(output.size(),frames);
        synth_.render(vehicle.data(),int(n),targets,active,wind.data());
        music_.read(std::span(score).first(n));
        if(hear_map) ambient_.read(std::span(ambience).first(n));
        if(active && targets.freewheel_rate>0) {
            const double advance=targets.freewheel_rate/kSampleRate;
            for(std::size_t i=0;i<n;++i) {
                freehub_phase_+=advance;
                if(freehub_phase_>=1.) {
                    freehub_phase_-=1.;
                    trigger(kSlotFreehub,vehicle_scope_,false,freehub_take_,i);
                    freehub_take_=(freehub_take_+1)%kFreehubTakes;
                }
            }
        }
        for(std::size_t i=0;i<n;++i) {
            for(int b=0;b<bus_count;++b) bus_gains_[b].next(settings_.level(AudioBus(b)));
            auto level=[&](AudioBus b){return bus_gains_[int(b)].value;};
            const auto scene=surroundings_.next(vehicle[i]);
            const auto ride=scene.self*((vehicle[i]+scene.reflection)*level(AudioBus::Vehicle))+
                            scene.wind*(wind[i]*level(AudioBus::Wind));
            const auto environment=hear_map?scene.environment+ambience[i]:scene.environment;
            const auto backing=environment*level(AudioBus::Ambient)+scene.others*level(AudioBus::Others)
                               +score[i]*level(AudioBus::Music);
            audio::Stereo front=ride;
            bool priority=false;
            for(auto& voice:voices_) {
                if(voice.riding && !active) continue;
                if(voice.delay) { --voice.delay; continue; }
                const auto& samples=voice.clip->samples;
                if(voice.cursor==samples.size()) continue;
                const float gain=voice.gain*level(voice.bus);
                priority|=voice.priority && gain>0 && voice.cursor<kSampleRate/3;
                front+=(voice.bus==AudioBus::Vehicle?scene.self:audio::centre)*(gain*samples[voice.cursor++]);
            }
            const float master=master_gain_.next(master_volume_);
#ifdef SDL_PLATFORM_IOS
            if(stream_) {
                output[i]=ios_playback(output_stage_,front,backing,master,priority);
                continue;
            }
#endif
            output[i]=output_stage_.render(front,backing,master,priority);
        }
        std::erase_if(voices_,[active](const ActiveVoice& v) {
            return (v.riding && !active) || v.cursor==v.clip->samples.size();
        });
        output=output.subspan(n);
    }
}

void AudioEngine::update(const Rider& rider, bool active) {
    sent_signal_=false;
    if (!stream_ || muted_ || master_volume_ <= 0) {
        voices_.clear();
        return;
    }
    static_assert(sizeof(audio::Stereo)==2*sizeof(float));
    const int queued = SDL_GetAudioStreamQueued(stream_);
    if (queued < 0) return;
    const int count = kSampleRate / 20 - queued / int(sizeof(audio::Stereo));
    if (count < 128) return;
    mix_buf_.resize(count);
    mix_stereo(mix_buf_,rider,active);
    if(SDL_PutAudioStreamData(stream_,mix_buf_.data(),count*int(sizeof(audio::Stereo)))) {
        sent_signal_=std::any_of(mix_buf_.begin(),mix_buf_.end(),[](auto sample) {
            return std::abs(sample.left)>.0001f || std::abs(sample.right)>.0001f;
        });
    }
}

} // namespace forzero
