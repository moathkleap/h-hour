// Original, compressed skyline studies. All dimensions are in map cells.
#pragma once
#include "Models.h"
namespace skyline {
constexpr Paint blue{90,164,199,Glass}, aqua{95,197,197,Glass}, sand{222,187,137,Plaster}, lamp{145,238,255,Glass,64};
inline void taper(Builder& b,float x,float z,float y,float h,float a,float c,Paint side,float depth=1) {
    auto ring=[&](float r){return std::vector<Vector2>{{x-r,z-r*depth},{x+r,z-r*depth},{x+r,z+r*depth},{x-r,z+r*depth}};};
    b.loft(ring(a),ring(c),y,y+h,side,kSteel);
}
inline void kingdom(Builder& b) {
    b.box({0,-.09f,0},{1.05f,.28f,.64f},kWhite,.06f);
    for(int i=0;i<12;++i){
        float y=.18f+.205f*i;
        b.box({0,y,0},{.82f,.203f,.37f},blue,.065f);
        b.box({0,y,0},{.826f,.013f,.375f},kSteel,.004f);
    }
    for(float s:{-1.f,1.f}){
        auto arc=[&](float h){float x=.33f*std::sqrt(h);
            return std::vector<Vector2>{{s*x,-.13f},{s*.408f,-.13f},{s*.408f,.13f},{s*x,.13f}};};
        for(int i=0;i<10;++i) b.loft(arc(i*.1f),arc((i+1)*.1f),2.64f+i*.092f,2.64f+(i+1)*.092f,blue,kWhite);
        b.beam({s*.405f,.18f,.135f},{s*.405f,3.56f,.135f},.026f,kSteel);
    }
    b.box({0,3.54f,0},{.82f,.073f,.26f},kWhite);
    b.box({0,3.565f,0},{.83f,.022f,.27f},lamp,.003f);
}
inline void faisaliah(Builder& b) {
    for(int i=0;i<8;++i){
        float w=.42f-i*.035f;
        taper(b,0,0,.25f*i,.25f,w,w-.035f,blue);
        b.box({0,.25f*i,0},{2*w+.02f,.025f,2*w+.02f},kWhite,.006f);
    }
    for(float x:{-1.f,1.f})for(float z:{-1.f,1.f})
        b.beam({x*.434f,0,z*.434f},{0,3.12f,0},.036f,kWhite);
    b.ball({0,2.23f,0},.207f,{249,182,54,Steel},20);
    b.tube({0,2.77f,0},{0,3.47f,0},.042f,.008f,kSteel);
}
inline void financial(Builder& b){
    for(int i=0;i<3;++i){
        float h=1.45f+i*.55f;
        b.enter({(i-1)*.365f,0,i==1?.23f:-.17f},.28f*i);
        taper(b,0,0,0,h*.52f,.16f,.215f,i==1?blue:aqua);
        taper(b,0,0,h*.52f,h*.48f,.215f,.11f,i==1?blue:aqua);
        for(float s:{-1.f,1.f})for(float z:{-1.f,1.f}){
            b.beam({s*.16f,0,z*.16f},{-s*.22f,h*.52f,z*.22f},.018f,kSteel);
            b.beam({-s*.22f,h*.52f,z*.22f},{s*.11f,h,z*.11f},.018f,kWhite);
        }
        b.leave();
    }
}
inline void fountain(Builder& b){
    b.tube({0,-.08f,0},{0,.06f,0},.5f,.45f,blue,28);
    b.tube({0,.05f,0},{0,2.85f,0},.083f,.026f,lamp);
    for(int i=0;i<11;i++){
        b.enter({},i*.5712f);
        float h=1.9f+.19f*(i%5);
        b.tube({0,.1f,0},{.085f,h,0},.026f,.013f,kWhite,6);
        b.ball({.11f,h+.03f,0},.031f,lamp,6);
        b.leave();
    }
}
inline void sail(Builder& b){
    b.tube({0,0,0},{0,1.98f,0},.04f,.012f,kSteel);
    for(float s:{-1.f,1.f})for(int i=0;i<6;i++){
        float y=.19f+i*.22f;
        b.box({s*.157f,y,0},{.58f-i*.077f,.203f,.37f},s>0?aqua:kWhite,.052f);
    }
}
inline void promenade(Builder& b){
    b.slab({0,-.07f,0},{1.22f,.17f,.75f},kSteel,kWhite);
    for(float x:{-.45f,0.f,.45f}){
        b.tube({x,.08f,0},{x,.52f,0},.025f,.016f,kSteel);
        b.tube({x,.52f,0},{x,.37f,0},.024f,.238f,kWhite,8);
        b.ball({x,.55f,0},.032f,lamp);
    }
}
inline void water(Builder& b,bool coastal){
    b.tube({0,-.1f,0},{0,1.36f,0},.19f,.104f,coastal?kWhite:sand,20);
    b.tube({0,1.1f,0},{0,1.52f,0},.13f,.46f,coastal?kWhite:sand,24);
    b.tube({0,1.52f,0},{0,1.69f,0},.46f,.46f,blue,24);
    b.tube({0,1.69f,0},{0,1.79f,0},.48f,.36f,kWhite,24);
    if(coastal){
        b.tube({0,1.79f,0},{0,2.18f,0},.29f,.29f,aqua,20);
        for(float y:{1.8f,1.97f,2.14f})b.tube({0,y,0},{0,y+.035f,0},.325f,.325f,kWhite,20);
    }
    b.tube({0,coastal?2.18f:1.79f,0},{0,coastal?2.55f:2.04f,0},.035f,.009f,kSteel);
}
inline void island(Builder& b){
    b.tube({0,-.18f,0},{0,.1f,0},.6f,.49f,sand,20);
    for(int i=0;i<6;i++){
        b.enter({},1.0472f*i);
        b.tube({.27f,.1f,0},{.27f,.68f,0},.045f,.029f,kWhite);
        b.leave();
    }
    b.tube({0,.65f,0},{0,.84f,0},.42f,.06f,aqua,12);
    b.ball({0,.9f,0},.052f,lamp);
}
inline void industry(Builder& b){
    for(float x:{-.29f,.02f,.33f}){
        b.tube({x,0,0},{x,.6f+x,0},.145f,.145f,kSteel);
        b.tube({x,.6f+x,0},{x,.64f+x,0},.15f,.055f,kWhite);
        b.pipe({{x,.63f+x,0},{x,.72f+x,0},{x,.72f+x,.24f},{x,.15f,.24f}},.024f,kYellow);
    }
    b.beam({-.38f,.15f,.24f},{.38f,.15f,.24f},.056f,kSteelDark);
}
inline void fort(Builder& b){
    taper(b,0,0,-.14f,.5f,.6f,.45f,sand);
    b.box({0,.36f,0},{.76f,.44f,.64f},kWhite);
    for(float x:{-.36f,.36f})for(float z:{-.3f,.3f}){
        b.tube({x,.32f,z},{x,.97f,z},.14f,.113f,kWhite,14);
        for(int i=0;i<8;i++)b.box({x+.094f*std::cos(i*.7854f),.97f,z+.094f*std::sin(i*.7854f)},{.04f,.055f,.04f},kWhite,.002f);
    }
    b.box({0,.36f,.326f},{.155f,.25f,.022f},kSteelDark,.006f);
}
inline void port(Builder& b){
    for(float x:{-.27f,.27f})for(float z:{-.2f,.2f})b.beam({x,0,z},{x,.81f,z*.6f},.048f,kYellow);
    b.beam({-.54f,.8f,0},{.6f,.8f,0},.104f,kYellow);
    for(float x:{-.5f,.55f})b.beam({x,.8f,0},{0,1.16f,0},.022f,kSteel);
    b.beam({0,.8f,0},{0,1.17f,0},.05f,kYellow);
    for(int i=0;i<3;i++)b.box({0,0,i*.21f-.21f},{.5f,.22f,.19f},i==0?kRed:i==1?blue:kWhite);
}
inline void farms(Builder& b){
    for(float x:{-.33f,0.f,.33f}){
        b.tube({x,.14f,-.38f},{x,.14f,.38f},.15f,.15f,{167,214,174,Glass},12);
        for(float z:{-.34f,0.f,.34f})b.tube({x,.14f,z},{x,.14f,z+.02f},.154f,.154f,kWhite,12);
    }
}
inline void palace(Builder& b){
    taper(b,0,0,-.08f,.78f,.45f,.39f,sand);
    for(float x:{-.28f,-.14f,0.f,.14f,.28f}){
        b.box({x,.7f,0},{.076f,.08f,.79f},sand);
        for(float z:{-.42f,.42f})b.box({x,.35f,z},{.05f,.15f,.02f},kSteelDark,.004f);
    }
    b.box({0,0,.45f},{.144f,.27f,.028f},kSteelDark);
}
struct Feature {const char* city; void (*build)(Builder&); float x,z;};
inline constexpr Feature features[]={
    {"riyadh",kingdom,-1.5f,-.85f},{"riyadh",faisaliah,1.45f,-.78f},{"riyadh",financial,0,1.42f},
    {"jeddah",fountain,-2,0},{"jeddah",sail,.8f,-1.3f},{"jeddah",promenade,-.55f,1.52f},
    {"dammam",[](Builder& b){water(b,true);},1.55f,-.56f},{"dammam",island,.6f,1.65f},{"dammam",industry,-1.65f,-.52f},
    {"jizan",fort,1.27f,-.62f},{"jizan",port,-1.49f,-.48f},{"jizan",promenade,.12f,1.67f},
    {"kharj",[](Builder& b){water(b,false);},0,-1.56f},{"kharj",palace,1.55f,.48f},{"kharj",farms,-1.46f,.7f}
};
}
