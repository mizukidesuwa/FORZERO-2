#include "platform/music_stream.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace forzero;
namespace fs=std::filesystem;
static void expect(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}

int main(int argc,char** argv) {
    try {
        expect(argc==3 || argc==4,"Expect asset dir and test dir, optionally render");
        const fs::path root=argv[1],out=argv[2];
        fs::create_directories(out);
        audio::MusicStream stream;
        stream.offline(true);
        std::array<audio::Stereo,733> frames;
        stream.read(frames);
        expect(!stream.playing() && stream.position()==0,"idle stream");
        for(auto track:{"firstlight","coastline","slipstream"}) {
            const auto file=root/(std::string(track)+".mp3");
            const auto info=audio::inspect_mp3(file);
            expect(info.seconds>90 && info.seconds<120 && info.trim>0 && info.trim<=1,"music probe");
            stream.play(file);
            std::ofstream raw;
            if(argc==4) raw.open(out/(std::string(track)+".f32"),std::ios::binary);
            double peak=0,energy=0,side=0;
            while(!stream.ended() && stream.position()<130.) {
                stream.read(frames);
                if(raw.is_open()) raw.write(reinterpret_cast<const char*>(frames.data()),sizeof(frames));
                for(auto f:frames) {
                    expect(std::isfinite(f.left+f.right),"non-finite samples");
                    peak=std::max(peak,double(std::abs(f.left)));
                    energy+=f.left*f.left;
                    side+=std::abs(f.left-f.right);
                }
            }
            expect(!stream.failed() && std::abs(stream.position()-info.seconds)<.01 &&
                energy>0 && side>0 && peak<=1,"decode length / stereo");
            std::cout<<track<<" "<<stream.position()<<" s peak "<<peak<<" rms "
                     <<std::sqrt(energy/(stream.position()*48000))<<"\n";
        }
        const auto path=root/"firstlight.mp3";
        stream.play(path,12.);
        stream.read(frames);
        expect(stream.playing() && stream.position()>12.,"seek");
        stream.pause(true);
        const double pos=stream.position();
        stream.read(frames);
        stream.read(frames);
        expect(pos==stream.position() && !stream.playing() && frames.back().left==0,"paused cursor");
        stream.pause(false);
        stream.read(frames);
        expect(stream.playing() && stream.position()>pos,"resume");
        for(int i=0;i<48;++i) stream.play(path,1.+i);
        stream.stop();
        expect(stream.position()==0 && !stream.playing(),"skip and stop");
        const auto invalid=out/"bad.mp3";
        std::ofstream(invalid)<<"not audio";
        stream.play(invalid);
        stream.read(frames);
        expect(stream.ended() && stream.failed(),"bad source");
        stream.play(path);
        stream.read(frames);
        expect(stream.playing() && !stream.failed(),"recovery");
        stream.close();
        std::cout<<"[PASS] streaming decoder, bounded reads, seeking, pause and recovery\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
