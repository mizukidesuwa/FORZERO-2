#include "render/hud_canvas.hpp"
#include <algorithm>
#include <cmath>

namespace forzero::hud {

// Handset wallpaper silhouettes. All coordinates below are fractions of the
// screen width above the waterline. No map geometry or textures are loaded.
void draw_skyline(Canvas& c,std::string_view map,float x,float lake,float w,Color horizon,
                  Color shore,Color steel,Color glow) {
    const auto haze=blend_tint(horizon,shore,.40f),far=blend_tint(horizon,shore,.68f);
    const auto light=blend_tint(shore,glow,.62f);
    const auto brick=blend_tint(shore,{.83f,.33f,.24f,1},.45f);
    auto X=[&](float a){return x+w*a;};
    auto Y=[&](float b){return lake-w*b;};
    auto slab=[&](float a,float b,float width,float height,Color color) {
        c.rect(X(a),Y(b+height),w*width,w*height,color);
    };
    auto line=[&](float a,float b,float d,float e,float r,Color tone) {
        c.stroke(X(a),Y(b),X(d),Y(e),std::max(.85f,w*r),tone);
    };
    auto disc=[&](float a,float b,float radius,Color color) {
        c.disc(X(a),Y(b),w*radius,color);
    };
    auto roof=[&](float a,float b,float span,float height,Color color) {
        const auto peak=c.point(X(a),Y(b+height),color);
        c.quad(c.point(X(a-span),Y(b),color),peak,peak,c.point(X(a+span),Y(b),color));
    };
    auto hill=[&](float peak,float height,float slope,Color color) {
        float old=0;
        for(int i=0;i<=44;++i) {
            const float u=i/44.f;
            const float v=std::max(.001f,height-slope*std::abs(peak-u)+.013f*std::sin(u*31)+.006f*std::cos(u*67));
            if(i) c.quad(c.point(X(u-1/44.f),lake,color),c.point(X(u-1/44.f),Y(old),color),
                         c.point(X(u),Y(v),color),c.point(X(u),lake,color));
            old=v;
        }
    };
    auto tower=[&](float a,float b,float width,float height,Color front,int rows,int cols) {
        slab(a,b,width,height,front);
        slab(a+width*.8f,b,width*.2f,height,blend_tint(front,steel,.68f));
        slab(a-.003f,b+height-.007f,width+.006f,.007f,steel);
        for(int i=0;i<rows;++i) for(int j=0;j<cols;++j) {
            const float sx=width*.75f/cols,sy=height*.88f/rows;
            slab(a+(.35f+j)*sx,b+(.42f+i)*sy,sx*.52f,sy*.48f,(i*7+j*3)%9?steel:light);
        }
    };
    auto trees=[&](float a,float b,float len,int count,Color tone) {
        for(int i=0;i<count;++i) {
            float u=a+len*i/count;
            const float r=.019f+.018f*((i*29)%19)/19;
            disc(u,b+r*.44f,r,tone);
            disc(u+.008f,b+r,r*.72f,tone);
            line(u-.006f,b+r*1.45f,u+.017f,b+r*1.2f,.003f,far);
        }
    };
    auto ridge=[&] {
        hill(.35f,.212f,.29f,haze);hill(.88f,.173f,.45f,far);hill(.105f,.152f,.38f,far);
    };
    auto arched_wall=[&](float at,int n,float side,float high,Color tone) {
        slab(0,at+high,1,.025f,tone);
        slab(0,at+high+.022f,1,.006f,light);
        for(int i=0;i<=n;++i) {
            const float u=(i+.5f)/n, previous=u-.5f/n,r=.5f/n-side;
            slab(std::max(0.f,previous-side),at,i==0 || i==n?side:side*2,high+.002f,tone);
            if(i==n) break;
            for(int j=0;j<14;++j) {
                const float a=j*3.14159265f/14,b=(j+1)*3.14159265f/14;
                auto arc=[&](float t){return c.point(X(u+r*std::cos(t)),Y(at+high-r+r*std::sin(t)),tone);};
                auto top=[&](float t){return c.point(X(u+r*std::cos(t)),Y(at+high+.001f),tone);};
                c.quad(arc(a),arc(b),top(b),top(a));
            }
        }
    };
    if(map=="tai-tam-tuk") {
        ridge();
        arched_wall(-.019f,8,.012f,.092f,steel);
        for(int i=0;i<26;++i) slab((i+.5f)/26,.101f,.004f,.018f,steel);
        slab(0,.119f,1,.004f,steel);
        tower(.12f,.102f,.092f,.076f,shore,1,2);
        roof(.166f,.177f,.058f,.028f,brick);
        for(int i=1;i<8;++i) slab(i/8.f-.016f,-.024f,.032f,.012f,steel);
    } else if(map=="bloomsbury") {
        for(int i=0;i<12;++i) {
            const float u=i/12.f,high=.104f+.032f*(i%3);
            tower(u,0,1/12.f,high,i%2?brick:far,3,3);
            slab(u+.009f,high,.014f,.024f,steel);
            slab(u+.046f,high,.01f,.021f,steel);
        }
        disc(.35f,.18f,.077f,steel);
        slab(.282f,.16f,.137f,.048f,shore);
        slab(.344f,.24f,.012f,.037f,steel);
        disc(.35f,.278f,.009f,light);
        slab(.11f,0,.48f,.128f,steel);
        slab(.13f,0,.44f,.012f,light);
        for(int i=0;i<9;++i) {
            const float a=.142f+i*.05f;
            slab(a,.01f,.017f,.124f,light);
            slab(a-.004f,.12f,.025f,.009f,horizon);
        }
        roof(.35f,.134f,.25f,.071f,light);
        roof(.35f,.14f,.20f,.05f,shore);
        disc(.35f,.161f,.012f,glow);
        trees(.66f,.001f,.33f,13,steel);
    } else if(map=="yuehai") {
        tower(.27f,0,.117f,.23f,brick,8,4);
        tower(.394f,0,.074f,.153f,shore,5,3);
        tower(.475f,0,.115f,.191f,far,7,4);
        tower(.10f,0,.19f,.098f,brick,3,7);
        trees(.034f,0,.94f,31,steel);
        for(float base:{.133f,.205f,.863f,.932f}) {
            const float a=base-.027f,high=base<.15f || base>.9f?.193f:.131f;
            line(base,0,a,high,.011f,steel);
            for(int i=0;i<8;++i) {
                const float t=3.14159f*(i+.25f)/7.5f,dx=.09f*std::cos(t),dy=.064f*std::sin(t);
                line(a,high,a+dx*.66f,high+dy*.9f,.012f,steel);
                line(a+dx*.66f,high+dy*.9f,a+dx,high+dy-.032f,.007f,steel);
            }
        }
    } else if(map=="shunde") {
        ridge();
        hill(.785f,.12f,.44f,shore);
        for(int i=0;i<6;++i) {
            const float b=.09f+i*.031f,span=.072f-i*.006f;
            slab(.778f-span*.55f,b,span*1.1f,.035f,brick);
            slab(.77f,b,.014f,.019f,light);
            roof(.778f,b+.023f,span,.022f,steel);
            for(int d:{-1,1}) line(.778f+d*span*.9f,b+.025f,.778f+d*span*1.17f,b+.032f,.005f,steel);
        }
        slab(.775f,.276f,.006f,.032f,steel);
        for(int i=0;i<4;++i) slab(.135f+i*.11f,0,.014f,.132f,steel);
        for(float high:{.066f,.104f}) slab(.106f,high,.402f,.012f,steel);
        roof(.305f,.125f,.18f,.041f,steel);
        slab(.25f,.083f,.109f,.028f,brick);
        trees(.53f,0,.45f,15,steel);
    } else if(map=="shunde2") {
        ridge();
        hill(.03f,.114f,.33f,shore);
        trees(.04f,0,.34f,15,steel);
        for(int j=0;j<4;++j) {
            const float a=.37f+j*.095f,b=.221f-(j%3)*.035f;
            for(int d:{-1,1}) {
                line(a,b,a+d*.026f,b+.026f,.008f,glow);
                line(a+d*.026f,b+.026f,a+d*.054f,b+.023f,.004f,glow);
            }
        }
        for(int i=0;i<15;++i) {
            const float a=.8f+i*.012f,b=.02f+i%5*.02f;
            line(a,-.051f,a-.026f,b,.004f,steel);
            line(a-.026f,b,a-.033f,b+.025f,.009f,light);
        }
    } else if(map=="gdut") {
        tower(.07f,0,.22f,.192f,brick,4,7);
        tower(.273f,0,.141f,.218f,shore,5,5);
        tower(.657f,0,.235f,.152f,brick,4,7);
        slab(0,.084f,1,.044f,steel);
        for(int i=0;i<23;++i) {
            const float a=.012f+i*.043f;
            slab(a,.089f,.036f,.025f,i%4==1?light:far);
            if(i%2==0) slab(a,0,.013f,.084f,steel);
        }
        slab(.43f,.035f,.224f,.012f,steel);
        trees(.04f,0,.352f,14,steel);trees(.68f,.001f,.298f,12,steel);
    } else if(map=="zzu") {
        tower(.30f,0,.146f,.226f,shore,5,5);
        tower(.337f,.225f,.071f,.036f,brick,1,3);
        slab(.364f,.255f,.012f,.04f,steel);
        disc(.372f,.187f,.03f,horizon);
        line(.372f,.187f,.372f,.205f,.004f,steel);
        line(.372f,.187f,.389f,.179f,.004f,steel);
        trees(.035f,0,.935f,29,steel);
        arched_wall(-.018f,10,.007f,.048f,far);
        line(.985f,-.04f,.962f,.13f,.027f,steel);
        line(.962f,.13f,.975f,.259f,.017f,steel);
        line(.971f,.178f,.879f,.239f,.012f,steel);
        for(int i=0;i<13;++i) {
            const float a=.81f+i*.014f,b=.217f+.038f*std::sin(.24f*i);
            disc(a,b,.019f,shore);
            const int n=7+(i*7%5);
            for(int j=0;j<n;++j) {
                const float xx=a-.014f*std::sin(.34f*j);
                line(xx,b-.014f*j,a-.014f*std::sin(.34f*(j+1)),b-.014f*(j+1),.004f,shore);
            }
        }
    }
}
} // namespace forzero::hud
