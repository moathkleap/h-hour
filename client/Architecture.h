// Rebuild the skyline at each research step. Keep the original street floor,
// launch lanes, pads and weapon pivots free. Local coordinates match the base mesh.
#pragma once
#include "Models.h"
namespace architecture {
constexpr Paint curtain{81,153,185,Glass}, glow{71,222,255,Glass,64}, pearl{224,231,225,Armour}, carbon{49,65,78,Steel};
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

} // namespace architecture
