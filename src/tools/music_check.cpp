#include "platform/music_stream.hpp"
#include "app/music_player.hpp"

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
        // The player owns the selection. A ride or menu change never reopens
        // a manually started track. External media vetoes automatic playback.
        const auto library=out/("player-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        using Scene=MusicPlayer::Scene;
        MusicPlayer player(stream,root,library);
        player.update(Scene::Ride,.016,true,true);
        expect(!stream.playing(),"outside media");
        player.update(Scene::Ride,.016,true,false);
        stream.read(frames);
        expect(player.view(20).theme==1 && stream.playing(),"automatic ride");
        player.command("play-firstlight");
        player.command("forward");
        player.update(Scene::Race,.016,true,true);
        stream.read(frames);
        expect(player.view(20).theme==0 && stream.position()>10 && stream.playing(),"manual selection survives race");
        player.command("toggle");
        const auto paused=stream.position();
        player.update(Scene::Menu,.016,true,false);
        stream.read(frames);
        expect(stream.position()==paused && !stream.playing(),"pause survives menu");
        player.command("toggle");
        player.command("more-slipstream");
        player.command("queue");
        player.command("next");
        player.command("liked");
        player.command("startup");
        player.command("forward");
        stream.read(frames);
        player.save();
        const auto saved=stream.position();
        stream.close();
        MusicPlayer resume(stream,root,library);
        resume.update(Scene::Menu,.1,false,false);
        expect(!stream.playing(),"muted startup");
        resume.update(Scene::Menu,.1,true,false);
        expect(resume.view(20).liked && resume.view(20).theme==2 && std::abs(stream.position()-saved)<.01,
               "queue, favorite and resume");
        resume.command("auto");
        resume.update(Scene::Menu,.1,true,true);
        expect(!stream.playing(),"automatic mode honors outside audio");
        resume.update(Scene::Menu,.1,true,false);
        stream.read(frames);
        expect(resume.view(20).theme==0 && stream.playing(),"return to automatic");
        stream.close();
        const auto index=library/"library.json";
        std::ofstream(index)<<"{broken";
        MusicPlayer broken(stream,root,library);
        broken.command("liked");
        broken.save();
        expect(!broken.can_import() && fs::file_size(index)==7,"protect damaged index");
        fs::remove(index);
        fs::remove(library);
        std::cout<<"[PASS] streaming decoder, seek, recovery, automatic music, manual queue and library protection\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
