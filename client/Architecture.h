// Rebuild the skyline at each research step. Keep the original street floor,
// launch lanes, pads and weapon pivots free. Local coordinates match the base mesh.
#pragma once
#include "Models.h"
namespace architecture {
constexpr Paint curtain{81,153,185,Glass}, glow{71,222,255,Glass,64}, pearl{224,231,225,Armour}, carbon{49,65,78,Steel};
struct Roof { float x,z,y,w,d; };
constexpr Roof roofs[]={
    {.95f,-.36f,.92f,1.42f,2.26f}, {.47f,0,.69f,.78f,1.45f},
    {-.28f,-.33f,.72f,1.8f,.84f}, {-.35f,-.4f,1.21f,2.71f,1.7f},
    {0,-.42f,.86f,2.22f,1.06f}, {-.74f,-.7f,.22f,.36f,.37f},
    {0,0,1.1f,1.85f,1.65f}, {0,-.76f,.81f,2.42f,.97f},
    {-.74f,-.74f,.19f,.39f,.39f}, {-.72f,-.62f,.26f,.4f,.43f},
    {-1.44f,-.6f,.72f,.77f,1.16f}, {-.71f,1.55f,.67f,2.38f,.76f},
    {-.72f,-.72f,.21f,.37f,.42f}, {-1.45f,.87f,.86f,.74f,1.7f}
};
static_assert(sizeof roofs/sizeof roofs[0] == gc::kBuildingTypes);
// The flight line faces -Z. The slipway opens towards +X. The vault
// spans the existing service hall and leaves the launch area unobstructed.
inline void hangarRoof(Builder& b,bool naval,int level) {
    const float w=naval?1.08f:1.19f, depth=naval?1.72f:.77f;
    const float y=naval?1.12f:.56f, rise=(naval?.38f:.24f)+.073f*(level-2);
    b.enter(naval?Vector3{-.92f,0,0}:Vector3{-.72f,0,1.55f},naval?PI*.5f:0);
    const int n=b.coarse?8:16;
    const auto arch=[&](int i,float z) {
        const float a=i*PI/n;
        return Vector3{-w*std::cos(a),y+rise*std::sin(a),z};
    };
    for(int i=0;i<n;i++) {
        const float z=depth*.5f;
        Vector3 p=arch(i,-z), q=arch(i+1,-z);
        b.sheet(p,q,arch(i+1,z),arch(i,z),i>=n/4 && i<3*n/4 && level>=4 ? curtain:kSteelDark);
        if(level>=3) b.sheet(p,q,{q.x,y,-z},{p.x,y,-z},level>=6?curtain:kSheet);
        b.sheet(arch(i,z),arch(i+1,z),{q.x,y,z},{p.x,y,z},kSheet);
        for(int j=0;j<=level-1;j++) {
            const float t=depth*(float(j)/(level-1)-.5f);
            b.beam(arch(i,t),arch(i+1,t),j==0 || j==level-1?.08f:.036f,j==0 && level>=6?glow:pearl);
        }
    }
    for(float s : {-1.f,1.f}) {
        b.box({s*w,.06f,0},{.11f,y,depth},carbon,.018f);
        for(float z : {-.5f*depth,.5f*depth})
            b.box({s*w,.07f,z},{.137f,y,.11f},pearl,.014f);
        if(level>=5) {
            b.beam({s*w,y,-.5f*depth},{s*.73f*w,y+rise*.87f,-.5f*depth},.122f,pearl);
            b.box({s*w,y*.56f,-depth*.5f-.062f},{.068f,y*.35f,.02f},glow,0);
        }
        if (level==7)
            b.tube({s*.22f,y+rise*.87f,0},{s*.12f,y+rise+.59f,0},.112f,.007f,pearl,5);
    }
    if(level>=4) b.box({0,y+.015f,-.5f*depth-.036f},{.89f,.061f,.09f},level==4?kTeam:glow,.006f);
    b.leave();
    if (naval) {
        for(float s : {-1.f,1.f}) {
            b.box({1.16f,.153f,s*1.33f},{1.5f,.033f,.047f},level>=5?glow:kYellow,0);
            if(level>=4) b.box({.98f,1.85f,s*1.39f},{.32f,.11f,.32f},carbon);
            if(level>=6) b.ball({.98f,2.003f,s*1.39f},.12f,curtain,12);
        }
    } else {
        if(level>=3) {
            const float h=.18f+.09f*(level-3);
            b.walls({1.25f,.52f,1.6f},{1.14f,h,.53f},Office,curtain,1,.2f,pearl,.03f);
            b.box({1.25f,.43f,1.6f},{1.19f,.125f,.56f},carbon);
            if(level>=5) b.box({1.25f,.5f+h,1.31f},{1.07f,.032f,.04f},glow,0);
        }
        if(level>=4) for(float s : {-1.f,1.f})
            b.beam({2.35f+s*.29f,.06f,1.4f},{2.35f+s*.18f,1.12f,1.4f},.076f,pearl);
    }
}

inline void build(Builder& b,gc::BuildingType t,int level){
    using B=gc::BuildingType;
    if(level<2)return;
    const Roof r=roofs[static_cast<size_t>(t)];
    const float w=r.w*.5f,d=r.d*.5f;
    const bool small=r.w<.6f;
    const float h=small?.18f:.34f;
    b.enter({r.x,0,r.z});
    // Grounded steel frame. Corner pilasters carry the upper deck.
    for(float x:{-w,w})for(float z:{-d,d})
        b.beam({x,.05f,z},{x,r.y+.04f,z},small?.035f:.063f,carbon);
    b.box({0,r.y-.035f,0},{2*w+.05f,.085f,2*d+.05f},own(kSteel),.015f);
    auto perimeter=[&](float f,float shift=0.f){
        float x=w*f,z=d*f;
        return std::vector<Vector2>{{shift-x,-.64f*z},{shift-.7f*x,-z},{shift+.7f*x,-z},{shift+x,-.64f*z},{shift+x,.64f*z},{shift+.7f*x,z},{shift-.7f*x,z},{shift-x,.64f*z}};
    };
    auto deck=[&](float y,float from,float to,float height,Paint material,float offset=0.f){
        b.loft(perimeter(from),perimeter(to,offset),y,y+height,material,carbon);
        b.loft(perimeter(to+.035f,offset),perimeter(to+.035f,offset),y+height,y+height+.033f,level>=4?glow:own(pearl),pearl);
    };
    float y=r.y+.05f;
    if(level==2){
        deck(y,.99f,.78f,.68f*h,curtain);
        for(int i=-2;i<=2;i++)b.beam({w*i*.34f,y,d},{w*i*.28f,y+.7f*h,d*.78f},.025f,kSteel);
        y+=.68f*h+.033f;
    }else if(level==3){
        for(int i=0;i<2;i++){
            deck(y,1-i*.18f,1-i*.18f,h*.82f,i?curtain:Paint{135,155,164,Office});
            y+=.82f*h+.033f;
        }
        for(int i=-1;i<=1;i++)b.box({w*i*.47f,y,-d*.35f},{w*.32f,.095f,d*.43f},{87,99,103,Louver},.008f);
    }else if(level==4){
        deck(y,.94f,.67f,h,carbon);
        for(float s:{-1.f,1.f})for(float z:{-d,d})b.beam({s*w,y,z},{s*w*.54f,y+h*1.74f,z*.7f},.056f,pearl);
        y+=h+.04f; deck(y,.65f,1,h*.67f,curtain); y+=h*.67f+.035f;
    }else if(level==5){
        for(float s:{-1.f,1.f}){
            b.enter({s*w*.54f,y,0});
            b.tube({0,0,0},{0,1.95f*h,0},.37f*w,.25f*w,curtain,8);
            for(int i=1;i<=3;i++) b.tube({0,h*.5f*i,0},{0,h*.5f*i+.032f,0},.35f*w,.35f*w,glow,8);
            b.leave();
        }
        y+=1.9f*h;deck(y,.96f,.7f,h*.32f,pearl);y+=.32f*h+.035f;
    }else if(level==6){
        for(int i=0;i<3;i++){
            deck(y,.95f-.15f*i,.8f-.15f*i,h*.87f,i==1?curtain:own(carbon));
            y+=.87f*h+.034f;
        }
        for(float s:{-1.f,1.f})b.beam({w*s,r.y,d},{w*s*.6f,y+.2f,d*.42f},small?.05f:.12f,pearl);
    }else{
        deck(y,1,.48f,h*.95f,carbon); y+=h;
        deck(y,.44f,.94f,h*1.15f,curtain); y+=h*1.15f+.04f;
        for(int i=0;i<3;++i){
            float scale=.96f-.19f*i;
            auto ring=perimeter(scale);
            for(size_t a=0;a<ring.size();++a){
                auto l=ring[a],q=ring[(a+1)%ring.size()];
                b.beam({l.x,y,l.y},{q.x,y,q.y},.033f,i==1?glow:pearl);
            }
            y+=h*.34f;
        }
        b.ball({0,y-.54f*h,0},h*.34f,glow,12);
    }
    if(t==B::Repair){
        // Articulated overhead tooling on the assembly floor.
        for(float s:{-1.f,1.f}){
            float x=s*w*.8f;
            b.beam({x,y,0},{x,y+.27f,0},.09f,kYellow);
            b.motion(x+r.x,y+.26f,2.1f,.36f);
            b.beam({x,y+.26f,0},{x*.5f,y+.42f,0},.077f,kYellow);
            b.beam({x*.5f,y+.42f,0},{x*.31f,y+.19f,0},.05f,carbon);
            b.ball({x*.31f,y+.19f,0},.045f,glow);
            b.still();
        }
    }else if(t==B::Power || t==B::Refinery){
        b.tube({0,y,0},{0,y+.37f,0},.16f,.12f,carbon);
        b.motion(r.x,y+.28f,4.6f);
        for(int i=0;i<6;i++)b.beam({0,y+.28f,.15f},{.26f*std::cos(i*1.0472f),y+.28f+.26f*std::sin(i*1.0472f),.15f},.043f,pearl);
        b.still();
    }else if(small){
        b.tube({0,y,0},{0,y+.2f,0},.032f,.015f,kSteel);
        b.ball({0,y+.2f,0},.037f,kBeacon);
    }
    b.leave();
}
}
