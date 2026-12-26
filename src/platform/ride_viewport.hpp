#pragma once

#include "render/hud_overlay.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace forzero {

// The world and the camera fill the entire drawable. HUD layout, pointers,
// touch steering and editors share the unobscured rectangle in window units.
class RideViewport {
    int width_=1,height_=1;
    SDL_Rect area_{0,0,1,1};
    bool full_=true;
public:
    RideViewport()=default;
    RideViewport(SDL_Window* window,int width,int height,bool simulate) :
        width_(std::max(1,width)),height_(std::max(1,height)) {
        SDL_Rect rect{};
        if(simulate) {
            const int inset=std::min(width_,height_);
            if(width_>=height_) rect={inset/8,0,width_-inset/8-inset/18,height_-inset/18};
            else rect={0,inset/7,width_,height_-inset/7-inset/13};
        } else if(!SDL_GetWindowSafeArea(window,&rect)) rect={};
        // A resize can be visible before the updated insets arrive.
        if(rect.x<0 || rect.y<0 || rect.w<=0 || rect.h<=0 ||
           rect.w>width_-rect.x || rect.h>height_-rect.y) rect={0,0,width_,height_};
        area_=rect;
        full_=rect.w==width_ && rect.h==height_;
    }
    int width() const {return area_.w;}
    int height() const {return area_.h;}
    double scene_x(double x) const {return (x*area_.w+area_.x)/width_;}
    double scene_y(double y) const {return (y*area_.h+area_.y)/height_;}
    Vec3 marker(Vec3 p) const {
        return {(p.x*width_-area_.x)/area_.w,(p.y*height_-area_.y)/area_.h,p.z};
    }
    // Preserve out-of-bounds releases so dragging beyond the safe edge
    // cancels a button or ends a held contact instead of leaving it stuck.
    void pointer(SDL_Event& e,bool to_screen=false) const {
        if(full_) return;
        const float dx=to_screen?float(area_.x):-float(area_.x);
        const float dy=to_screen?float(area_.y):-float(area_.y);
        switch(e.type) {
        case SDL_EVENT_FINGER_DOWN: case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP: case SDL_EVENT_FINGER_CANCELED: {
            auto& p=e.tfinger;
            const float sx=to_screen?float(area_.w)/width_:float(width_)/area_.w;
            const float sy=to_screen?float(area_.h)/height_:float(height_)/area_.h;
            p.x=p.x*sx+dx/(to_screen?width_:area_.w);
            p.y=p.y*sy+dy/(to_screen?height_:area_.h);
            p.dx*=sx;
            p.dy*=sy;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
            e.button.x+=dx;
            e.button.y+=dy;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            e.motion.x+=dx;
            e.motion.y+=dy;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            e.wheel.mouse_x+=dx;
            e.wheel.mouse_y+=dy;
            break;
        default: break;
        }
    }
    void draw_into(const HudState& state,int w,int h,std::vector<HudVertex>& verts,std::vector<UiButton>* buttons,
                   JourneyLayout* out_journey_layout=nullptr) const {
        if(full_) {
            build_game_hud_into(state,w,h,verts,buttons,{},out_journey_layout);
            return;
        }
        const float sx=float(area_.w)/width_,sy=float(area_.h)/height_;
        const float dx=2.f*area_.x/width_+sx-1.f,dy=1.f-sy-2.f*area_.y/height_;
        const HudMargins margins{float(area_.x)/area_.w,float(area_.y)/area_.h,
            float(width_-area_.x-area_.w)/area_.w,float(height_-area_.y-area_.h)/area_.h};
        build_game_hud_into(state,int(std::lround(w*sx)),int(std::lround(h*sy)),verts,buttons,margins,out_journey_layout);
        for(auto& v:verts) {
            v.x=v.x*sx+dx;
            v.y=v.y*sy+dy;
        }
    }
    std::vector<HudVertex> draw(const HudState& state,int w,int h,std::vector<UiButton>* buttons,
                                JourneyLayout* out_journey_layout=nullptr) const {
        std::vector<HudVertex> verts;
        draw_into(state,w,h,verts,buttons,out_journey_layout);
        return verts;
    }
};

} // namespace forzero
