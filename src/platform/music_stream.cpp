#include "platform/music_stream.hpp"
#define DR_MP3_IMPLEMENTATION
#include <dr_mp3.h>
#include <SDL3/SDL.h>
#include <array>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace forzero::audio {
namespace {
constexpr int rate=48000;
constexpr std::size_t block=1024, capacity=12*block;
namespace fs=std::filesystem;

class Decoder {
    drmp3 mp3_{};
    std::unique_ptr<SDL_AudioStream,decltype(&SDL_DestroyAudioStream)> converter_{nullptr,SDL_DestroyAudioStream};
    bool eof_=false;
public:
    explicit Decoder(const fs::path& file) {
        std::error_code ec;
        if(!fs::is_regular_file(fs::symlink_status(file,ec)) || fs::file_size(file,ec)>64u*1024u*1024u)
            throw std::runtime_error("请选择 64 MiB 以内的 MP3");
#ifdef _WIN32
        const auto ok=drmp3_init_file_w(&mp3_,file.c_str(),nullptr);
#else
        const auto ok=drmp3_init_file(&mp3_,file.c_str(),nullptr);
#endif
        if(!ok) throw std::runtime_error("无法读取 MP3");
        if(mp3_.channels<1 || mp3_.channels>2 || mp3_.sampleRate<8000 || mp3_.sampleRate>48000) {
            drmp3_uninit(&mp3_);
            throw std::runtime_error("不支持的 MP3 格式");
        }
    }
    ~Decoder() {drmp3_uninit(&mp3_);}
    void start(double seconds) {
        if(seconds>0 && !drmp3_seek_to_pcm_frame(&mp3_,drmp3_uint64(seconds*mp3_.sampleRate)))
            throw std::runtime_error("无法定位曲目");
        const SDL_AudioSpec input{SDL_AUDIO_F32,int(mp3_.channels),int(mp3_.sampleRate)};
        const SDL_AudioSpec output{SDL_AUDIO_F32,2,rate};
        converter_.reset(SDL_CreateAudioStream(&input,&output));
        if(!converter_) throw std::runtime_error("无法转换采样率");
    }
    std::size_t decode(std::span<Stereo> out) {
        static_assert(sizeof(Stereo)==2*sizeof(float));
        auto* stream=converter_.get();
        while(!eof_) {
            int available=SDL_GetAudioStreamAvailable(stream);
            if(available<0) throw std::runtime_error("音乐转换失败");
            if(available>=int(out.size_bytes())) break;
            std::array<float,2*1152> buf;
            const auto n=drmp3_read_pcm_frames_f32(&mp3_,1152,buf.data());
            if(!n) {
                if(!SDL_FlushAudioStream(stream)) throw std::runtime_error("曲目结尾无法读取");
                eof_=true;
            } else if(!SDL_PutAudioStreamData(stream,buf.data(),int(n*mp3_.channels*sizeof(float)))) {
                throw std::runtime_error("音乐转换失败");
            }
        }
        const int bytes=SDL_GetAudioStreamData(stream,out.data(),int(out.size_bytes()));
        if(bytes<0) throw std::runtime_error("音乐转换失败");
        return std::size_t(bytes)/sizeof(Stereo);
    }
    MusicInfo inspect() {
        std::array<float,2*1152> buf;
        std::uint64_t samples=0;
        double energy=0, peak=0;
        const auto per_sec=mp3_.sampleRate*mp3_.channels;
        while(const auto n=drmp3_read_pcm_frames_f32(&mp3_,1152,buf.data())) {
            const auto count=n*mp3_.channels;
            samples+=count;
            if(samples>std::uint64_t(per_sec)*3600) throw std::runtime_error("曲目过长");
            for(std::size_t i=0;i<count;++i) {
                const double x=buf[i];
                if(!std::isfinite(x)) throw std::runtime_error("损坏的 MP3");
                energy+=x*x;
                peak=std::max(peak,std::abs(x));
            }
        }
        if(samples<per_sec/4 || !peak) throw std::runtime_error("无有效音乐");
        return {double(samples)/per_sec,float(std::min({1.,.046/std::sqrt(energy/samples),.55/peak}))};
    }
};
} // namespace

MusicInfo inspect_mp3(const fs::path& path) { return Decoder(path).inspect(); }

struct MusicStream::State {
    mutable std::mutex mutex;
    std::condition_variable ready;
    std::array<Stereo,capacity> ring{};
    std::size_t first=0, size=0;
    std::uint64_t epoch=0, consumed=0;
    fs::path path;
    double start=0;
    bool quit=false, paused=false, eof=false, error=false, loop=false;
    float gain=1, fade=0;
    Stereo previous{};
    std::thread worker;

    State():worker([this]{run();}) {}
    ~State() {
        {std::lock_guard lock(mutex);quit=true;}
        ready.notify_one();
        worker.join();
    }

    void run() {
        std::unique_lock lock(mutex);
        std::uint64_t seen=0;
        while(true) {
            ready.wait(lock,[&]{return quit || seen!=epoch;});
            if(quit) return;
            seen=epoch;
            if(path.empty()) continue;
            const auto file=path;
            const double offset=start;
            const bool repeat=loop;
            lock.unlock();
            bool bad=false, any=false;
            try {
                std::array<Stereo,block> pcm;
                // Reopen only on the decoder thread. Keep the tail in the ring
                // while decoding the next loop, without resetting the fade.
                for(double at=offset;;at=0) {
                    Decoder decoder(file);
                    decoder.start(at);
                    any=false;
                    while(const auto n=decoder.decode(pcm)) {
                        any=true;
                        lock.lock();
                        ready.wait(lock,[&]{return quit || seen!=epoch || size+n<=capacity;});
                        if(quit) return;
                        if(seen!=epoch) {lock.unlock();break;}
                        const auto dest=(first+size)%capacity;
                        const auto a=std::min(n,capacity-dest);
                        std::copy_n(pcm.begin(),a,ring.begin()+dest);
                        std::copy_n(pcm.begin()+a,n-a,ring.begin());
                        size+=n;
                        lock.unlock();
                        ready.notify_one();
                    }
                    if(!repeat || !any) break;
                    std::lock_guard guard(mutex);
                    if(quit || seen!=epoch) break;
                }
            } catch(const std::exception&) {bad=true;}
            lock.lock();
            if(seen==epoch) {
                eof=true;
                error=bad || !any;
                ready.notify_one();
            }
        }
    }

    void pull(std::span<Stereo> frames,bool offline) {
        std::unique_lock lock(mutex);
        if(offline && !paused && !path.empty())
            ready.wait(lock,[&]{return size>=frames.size() || eof;});
        const auto count=paused ? std::size_t(0) : std::min(size,frames.size());
        for(std::size_t i=0;i<count;++i) {
            const auto frame=ring[(first+i)%capacity];
            fade=std::min(1.f,fade+1.f/7200);
            const float tail=eof?std::min(1.f,float(size-i)/2400):1.f;
            auto clean=[&](float x){return std::isfinite(x)?std::clamp(x,-1.f,1.f)*gain*fade*tail:0.f;};
            previous=frames[i]={clean(frame.left),clean(frame.right)};
        }
        first=(first+count)%capacity;
        size-=count;
        consumed+=count;
        lock.unlock();
        if(count) ready.notify_one();
        // A user skip, pause or a temporary starvation must not leave a step.
        for(auto& f:frames.subspan(count)) {
            previous=previous*.97f;
            if(std::abs(previous.left)+std::abs(previous.right)<1e-8f) previous={};
            f=previous;
            fade=0;
        }
    }
};

MusicStream::MusicStream()=default;
MusicStream::~MusicStream()=default;
void MusicStream::close() {state_.reset();}
void MusicStream::play(const fs::path& path,double start,float gain,bool loop) {
    if(path.empty()) {stop();return;}
    if(!state_) state_=std::make_unique<State>();
    auto& s=*state_;
    std::lock_guard lock(s.mutex);
    ++s.epoch;
    s.path=path;
    s.loop=loop;
    s.start=std::isfinite(start)?std::clamp(start,0.,3600.):0;
    s.gain=std::clamp(gain,0.f,1.f);
    s.fade=0;
    s.consumed=s.first=s.size=0;
    s.eof=s.error=s.paused=false;
    s.ready.notify_one();
}
void MusicStream::pause(bool value) {
    if(state_) state_->paused=value;
}
void MusicStream::stop() {
    if(!state_) return;
    auto& s=*state_;
    std::lock_guard lock(s.mutex);
    ++s.epoch;
    s.path.clear();
    s.paused=true;
    s.first=s.size=s.consumed=0;
    s.start=0;
    s.eof=s.error=false;
    s.ready.notify_one();
}
double MusicStream::position() const {
    return state_?state_->start+double(state_->consumed)/rate:0.;
}
bool MusicStream::ended() const {
    if(!state_) return false;
    std::lock_guard lock(state_->mutex);
    return state_->eof && !state_->size;
}
bool MusicStream::failed() const {
    if(!state_) return false;
    std::lock_guard lock(state_->mutex);
    return state_->error;
}
bool MusicStream::playing() const {
    return state_ && !state_->path.empty() && !state_->paused && !ended();
}
void MusicStream::read(std::span<Stereo> frames) {
    if(!state_) {std::fill(frames.begin(),frames.end(),Stereo{});return;}
    while(!frames.empty()) {
        auto chunk=frames.first(std::min(frames.size(),block));
        state_->pull(chunk,offline_);
        frames=frames.subspan(chunk.size());
    }
}

} // namespace forzero::audio
