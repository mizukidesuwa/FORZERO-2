#pragma once
#include "app/garage.hpp"
#include "app/journey.hpp"
#include "app/verify_ride_ui.hpp"
#include <fstream>
#include <iostream>

namespace forzero {

// Two independent game processes. Only the verification clipboard and completion
// acknowledgement use files. Joining, riding and all results use the game socket.
struct FriendsCheck : RideUiCheck {
    bool host=false;
    std::string clipboard;
    int step=0;
    bool saw_peer=false;
    void advance(const RideNavigation& nav,const Journey& j,const TimeTrialSession& trial,
                 int w,int h,const std::string& dir,double ms) {
        using A=UiAction;
        const auto& room=j.friends;
        const auto role=std::string(host?"host":"guest");
        const auto base=std::filesystem::path(dir);
        auto expect=[&](bool ok) {
            if (!ok) throw std::runtime_error("Friends "+role+" step "+std::to_string(step)+
                " trial "+std::to_string(int(trial.phase()))+" gate "+std::to_string(trial.next_gate())+
                " "+room.hud()+" "+j.view.page.title+" "+j.view.page.body);
        };
        auto shot=[&](const std::string& file) { capture=(base/(role+"-"+file+".bmp")).string(); };
        auto pick=[&](const std::string& id) {
            expect(j.screen==Journey::Room);
            const auto& rows=j.view.page.rows;
            auto it=std::find_if(rows.begin(),rows.end(),[&](auto& row){return row.id==id;});
            if (it==rows.end() || !it->enabled) return false;
            if (nav.buttons.empty() || rows.size()!=j.view.sheets.size()) return false;
            int index=int(it-rows.begin());
            if (j.view.sheets.at(index)!=j.view.sheet) {
                click(nav,A::JourneyTurn,true,w,h,j.view.sheets.at(index)>j.view.sheet?1:-1);
                return false;
            }
            click(nav,A::JourneyPick,true,w,h,index);
            return true;
        };
        auto read=[&](const char* name) {
            std::ifstream input(base/name);
            std::string line;
            std::getline(input,line);
            return line;
        };
        auto write=[&](const char* name) {
            std::ofstream output(base/name);
            output<<clipboard<<'\n';
            expect(bool(output));
        };
        capture.clear();
        expect(!dir.empty() && ms<120000);
        switch (step) {
        case 0:
            key(SDL_SCANCODE_F4);
            shot("01-menu");
            break;
        case 1:
            if (!host) {
                clipboard=read("invite.txt");
                if (!clipboard.starts_with("FZ2-1 127.0.0.1:") || clipboard.find('#')+9!=clipboard.size()) return;
            }
            if (!pick(host?"host":"join")) return;
            break;
        case 2:
            expect(room.active());
            if (host && !pick("copy")) return;
            break;
        case 3:
            expect(room.active());
            if (host) {
                expect(clipboard==room.invite() && clipboard.starts_with("FZ2-1 127.0.0.1:"));
                write("invite.txt");
            }
            if (!pick("ready")) return;
            shot("02-ready");
            break;
        case 4:
            expect(room.active());
            if (host && !pick("start")) return;
            break;
        case 5:
            expect(room.active());
            if (!room.racing() || room.poses().empty()) return;
            expect(trial.phase()==TrialPhase::Countdown && trial.isolated() && !trial.team() &&
                   trial.active_route().route_code.starts_with("R1.bloomsbury.n."));
            shot("03-countdown");
            key(SDL_SCANCODE_W,true);
            key(SDL_SCANCODE_LSHIFT,true);
            break;
        case 6:
            expect(room.active() && room.racing());
            if (trial.elapsed_ms()<1500 || room.poses().size()!=1 || room.poses().front().travel<1) return;
            saw_peer=true;
            shot("04-race");
            break;
        case 7:
            expect(room.active() && saw_peer);
            if (room.racing()) return;
            expect(j.screen==Journey::Room && j.view.page.title=="比赛结束" &&
                j.view.page.body.find("退赛")==std::string::npos &&
                j.view.page.body.find("冠军")!=std::string::npos &&
                j.view.page.body.find(" 秒")!=j.view.page.body.rfind(" 秒"));
            shot("05-standings");
            std::cout<<"["<<role<<"] "<<j.view.page.body<<'\n';
            break;
        case 8:
            expect(room.rival_parts().has_value());
            key(SDL_SCANCODE_F4);
            break;
        case 9:
            key(SDL_SCANCODE_TAB);
            break;
        case 10:
            click(nav,A::GarageCommand,true,w,h,GarageState::opponent);
            shot("06-opponent");
            break;
        case 11:
            if (host) {
                if (read("guest-complete.txt")!=clipboard) return;
            } else write("guest-complete.txt");
            passed=true;
            std::cout<<"[PASS] "<<role<<" joined, started, saw moving peer and finished in multiplayer standings\n";
            break;
        }
        ++step;
    }
};
} // namespace forzero
