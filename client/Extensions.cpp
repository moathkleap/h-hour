// Industrial and defensive campuses, levels 2-7. The original utility sites
// and the first rotating stations are in Structures.cpp.
#include "Architecture.h"
#include <cmath>

namespace {
using T=gc::BuildingType;
using namespace architecture;
constexpr Paint zinc{177,190,197,Steel}, graphite{67,80,91,Armour}, amber{250,177,51,Painted,64};
constexpr Paint deck{141,145,144,Apron}, darkGlass{44,104,144,Glass};
Paint light(int l) { return l>=6 ? glow : amber; }

void pad(Builder& b,float w=2,float d=2) {
    b.slab({0,-.7f,0},{w-.1f,.76f,d-.1f},kConcreteDark,deck,.026f);
    if (b.coarse) return;
    for (float s : {-1.f,1.f}) {
        b.box({0,.06f,s*(d*.5f-.095f)},{w-.2f,.012f,.04f},pearl,0);
        for (float r : {-1.f,1.f})
            b.box({s*(w*.5f-.14f),.061f,r*(d*.5f-.17f)},{.09f,.043f,.17f},kYellow);
    }
}

// A stepped equipment room. Positive Z is the apron side.
void block(Builder& b,float x,float z,float w,float h,float d,int l) {
    b.enter({x,.06f,z});
    b.slab({0,0,0},{w,h,d},graphite,kRoof,.034f);
    b.box({0,h-.17f,0},{w+.026f,.095f,d+.026f},l>=4?darkGlass:kVent);
    b.box({0,h-.06f,0},{w+.065f,.065f,d+.065f},pearl);
    b.box({0,h-.218f,d*.5f+.014f},{w*.53f,.045f,.025f},kTeam,0);
    b.box({0,h+.005f,0},{w-.09f,.022f,d-.09f},kSteelDark);
    for (float s : {-1.f,1.f}) {
        for (float r : {-1.f,1.f}) {
            const float a=s*(w*.5f-.051f);
            b.beam({a,.04f,r*(d*.5f+.075f)},{a,h-.022f,r*(d*.5f)},.1f,zinc);
            if (!b.coarse) b.box({a,.09f,r*(d*.5f+.113f)},{.065f,.083f,.025f},kTeam);
        }
        b.box({0,h-.066f,s*(d*.5f+.035f)},{w*.48f,.025f,.02f},light(l),0);
    }
    b.leave();
}

void vessel(Builder& b,float x,float z,float r,float h,int l) {
    if (b.coarse) {
        b.tube({x,.06f,z},{x,h+.06f,z},r,r,zinc,14);
        return;
    }
    b.storageTank({x,.06f,z},r,h,zinc,l>=6?curtain:kSteelDark);
    b.tube({x,h+.06f,z},{x,h+.116f,z},.076f,.076f,carbon,10);
    b.tube({x,.06f+h*.69f,z},{x,.06f+h*.72f,z},r*1.016f,r*1.016f,light(l),28,false);
}

void powerPlant(Builder& b,int l) {
    pad(b);
    // Exhaust collars match the steam emitters in the power plan.
    for (float z : {-.47f,.45f}) {
        b.enter({-.47f,0,z});
        const float h=z<0?1.12f:1.05f, r=.21f+.015f*l;
        b.tube({0,.06f,0},{0,.35f,0},.39f,r,graphite,16);
        b.tube({0,.35f,0},{0,h-.21f,0},r,l==2?.16f:r*.82f,l>=5?curtain:kSheet,20);
        b.tube({0,h-.21f,0},{0,h-.04f,0},l==2?.16f:r*.82f,r,zinc,20);
        b.tube({0,h-.04f,0},{0,h,0},r+.02f,r+.02f,pearl,20,false);
        b.tube({0,h-.055f,0},{0,h-.034f,0},r*.95f,r*.95f,kBlack,20);
        if (l>=3) for (float y : {.35f,h-.235f})
            b.tube({0,y,0},{0,y+.042f,0},r+.01f,r+.01f,l>=5?glow:kYellow,20);
        if (l>=4) for (int i=0;i<(l==7?8:4);++i) {
            b.enter({},i*2*PI/(l==7?8:4));
            b.beam({r+.025f,.24f,0},{r-.008f,h-.05f,0},.054f,pearl);
            b.leave();
        }
        b.leave();
    }
    const float h=.35f+.043f*l;
    block(b,.41f,.13f,.85f,h,1.27f,l);
    for (int i=0;i<(l==2?2:3);++i) {
        const float x=.19f+.215f*i;
        if (b.coarse) {
            b.tube({x,h+.18f,.61f},{x,h+.18f,-.62f},.074f,.074f,zinc,7);
            b.tube({x,h+.19f,-.62f},{x,.07f,-.62f},.074f,.074f,zinc,7);
            continue;
        }
        b.pipe({{x,h+.08f,.71f},{x,h+.2f,.49f},{x,h+.2f,-.54f},{x,h+.11f,-.7f},{x,.09f,-.7f}},.068f,zinc,12);
        for(float z : {-.37f,.29f}) b.tube({x,h+.2f,z},{x,h+.2f,z+.047f},.081f,.081f,carbon);
    }
    if (l>=4) {
        const float y=h+.37f+(l-4)*.065f;
        b.tube({.4f,h+.085f,-.15f},{.4f,y,-.15f},.251f,.218f,l>=6?glow:carbon,12);
        for (float m : {y-.065f,y}) b.tube({.4f,m,-.15f},{.4f,m+.046f,-.15f},.253f,.253f,pearl,12);
        if (l>=6) for(int i=0;i<6;++i) {
            b.enter({.4f,0,-.15f},i*PI/3);
            b.beam({.33f,h+.06f,0},{.218f,y+.04f,0},.06f,graphite);
            b.leave();
        }
    }
    if (l==7) b.ball({.4f,h+.57f,-.15f},.19f,curtain,14,.82f,true);
}

void oilField(Builder& b,int l) {
    pad(b);
    animateJack(b,l>=5?-.61f:-.35f,.87f);
    if (l>=5) animateJack(b,-.1f,.75f);
    const int n=l==2?1:l>=6?3:2;
    for (int i=0;i<n;++i) {
        float x=-.67f+.417f*i;
        vessel(b,x,.53f,.179f,.32f+.047f*l-.05f*(i%2),l);
        b.pipe({{x,.24f,.56f},{x,.24f,.79f},{x,.21f,.83f}},.021f,kYellow);
    }
    b.tube({-.67f,.21f,.83f},{.56f,.21f,.83f},.021f,.021f,kYellow,8);
    block(b,.593f,.467f,.46f,l>=4?.39f:.31f,.39f,l);
    b.pipe({{.76f,.24f,.45f},{.82f,.24f,.36f},{.82f,.24f,-.65f},{.62f,.24f,-.65f},{.62f,.08f,-.65f}},.034f,kRustPipe);
    if (l==4 || l==7) {
        b.lattice({-.78f,.06f,-.65f},1.08f,.19f,.084f,4,.019f,graphite);
        b.box({-.78f,1.14f,-.65f},{.165f,.055f,.165f},kYellow);
        b.ball({-.78f,1.2f,-.65f},.035f,kBeacon,8);
    }
}

void refinerySite(Builder& b,int l) {
    pad(b,4,3);
    const int n=l==2?2:l<6?3:4;
    const float r=1.29f/n;
    for (int i=0;i<n;++i) {
        const float x=-1.81f+(i+.5f)*2.92f/n;
        vessel(b,x,.47f,r,.59f+.073f*l+.12f*(i%2),l);
        b.pipe({{x,.31f,.47f},{x,.31f,1.12f},{x,.22f,1.21f},{x,.07f,1.21f}},.05f,graphite);
    }
    block(b,-1.1f,-.82f,1.29f,.46f+.052f*l,.68f,l);
    block(b,1.52f,.42f,.57f,.41f,.99f,l);
    if (!b.coarse) b.cooler({-1.35f,.55f+.052f*l,-.81f},.8f);
    for (int i=0;i<2;++i) {
        float y=.17f+.14f*i;
        b.pipe({{-1.76f,y,1.21f},{1.5f,y,1.21f},{1.77f,y,.98f},{1.77f,y,-1.17f}},.045f,i?kYellow:kSteel,10);
    }
    // Tall flare and steam column, followed by the fractionating bank.
    const int columns=l>=5?4:l>=3?3:2;
    for (int i=0;i<columns;++i) {
        float x=i==0?1.72f:i==1?.05f:.55f+(i-2)*.53f;
        float h=i==0?1.97f:i==1?1.44f:.86f+.104f*l-.25f*(i-2);
        float z=i==0?-1.2f:-.95f, radius=i==0?.073f:.178f;
        b.tube({x,.06f,z},{x,h,z},radius*1.15f,radius,zinc,18);
        if (!i && !b.coarse) b.lattice({x,.06f,z},1.42f,.32f,.19f,5,.021f,carbon);
        for (float y : {h*.44f,h*.76f,h-.084f})
            b.tube({x,y,z},{x,y+.069f,z},radius+.034f,radius+.034f,i?graphite:kRed,16);
        if (!b.coarse) {
            b.ladder({x,.07f,z+radius+.045f},h-.12f,PI/2,kYellow);
            b.pipe({{x,h*.68f,z},{x,h*.68f,-.48f},{x,.22f,-.48f},{-.65f,.22f,-.48f}},.032f,kRustPipe);
        }
    }
    if (l==4 || l>=6) {
        b.truss({-1.59f,1.13f,-.31f},{1.51f,1.13f,-.31f},.162f,12,.028f,kYellow);
        for (float x : {-1.59f,1.51f}) b.beam({x,.06f,-.31f},{x,1.18f,-.31f},.095f,carbon);
    }
    if (l==7) b.dish({-.9f,.91f,-.81f},.29f,.43f,.72f);
}

void bay(Builder& b,float x,float z,float width,int l) {
    b.enter({x,.06f,z});
    b.box({0,0,0},{width,.41f,.08f},carbon);
    b.box({0,0,.042f},{width-.088f,.325f,.023f},kBlack,0);
    b.box({0,.258f,.062f},{width-.086f,.099f,.026f},kVent,0);
    b.box({0,.403f,.05f},{width+.05f,.043f,.17f},kYellow);
    b.box({0,.36f,.084f},{width*.64f,.03f,.03f},light(l));
    for (float s : {-1.f,1.f}) {
        b.box({s*(width*.5f-.025f),0,.073f},{.062f,.41f,.075f},zinc);
        b.box({s*width*.46f,.003f,.765f},{.021f,.008f,1.25f},kYellow,0);
    }
    b.leave();
}

void depot(Builder& b,int l) {
    pad(b,3,3);
    const float h=.581f+.044f*(l-2);
    block(b,0,-.728f,2.51f,h,1.04f,l);
    const int n=l==2?2:l>=5?4:3;
    for (int i=0;i<n;++i) {
        const float x=(i-(n-1)*.5f)*2.21f/n;
        bay(b,x,-.185f,2.01f/n,l);
        if (i!=1 || l<=3) {
            const float z=.53f+.186f*(i%2);
            if (b.coarse) b.box({x,.06f,z},{.25f,.28f,.74f},kSheet);
            else parkedTruck(b,x,z);
        } else for (int j=0;j<3;++j)
            b.box({x,.067f,.24f+j*.28f},{.33f,.226f,.25f},j==1?kYellow:kSheet);
    }
    for (float x : {-.8f,0.f,.8f}) b.box({x,h+.088f,-.77f},{.52f,.058f,.64f},kVent);
    if (l>=3) {
        float y=h+.104f;
        b.walls({-.46f,y,-.76f},{1.26f,.29f,.69f},Office,zinc,1,.18f,kRoofPale);
        b.box({-.46f,y+.287f,-.76f},{1.35f,.055f,.77f},pearl);
        b.box({-.46f,y+.214f,-.403f},{1.2f,.044f,.029f},kTeam);
    }
    if (l>=4) {
        for (float x : {-1.21f,1.21f}) b.beam({x,.06f,.535f},{x,.707f,.535f},.094f,graphite);
        b.slab({0,.672f,.249f},{2.61f,.054f,.84f},carbon,l==4?kSheet:curtain);
        b.box({0,.688f,.67f},{2.66f,.044f,.054f},light(l));
        if (!b.coarse) for (int i=-3;i<=3;++i) b.box({.4f*i,.727f,.242f},{.044f,.019f,.861f},pearl);
    }
    if (l>=5) {
        float y=l==5?1.17f:1.51f;
        b.box({.864f,h+.09f,-.8f},{.48f,y-h-.09f,.53f},kSheet);
        b.box({.864f,y,-.8f},{.67f,.189f,.675f},darkGlass,.035f);
        b.box({.864f,y+.179f,-.8f},{.74f,.061f,.74f},pearl);
        if (l>=6) b.dish({.864f,y+.24f,-.8f},.238f,.51f,.69f);
    }
    if (l==7) {
        b.truss({-1.23f,1.09f,.54f},{1.23f,1.09f,.54f},.172f,10,.024f,graphite);
        for (float x : {-1.21f,1.21f}) b.beam({x,.73f,.535f},{x,1.09f,.535f},.094f,kYellow);
    }
}

void workshop(Builder& b,int l) {
    pad(b,3,3);
    block(b,0,-.941f,2.56f,.631f,.609f,l);
    bay(b,0,-.61f,1.18f,l);
    b.slab({0,.069f,.35f},{1.674f,.095f,1.84f},graphite,kSteelDark);
    for (float s : {-1.f,1.f}) {
        b.box({s*.461f,.164f,.35f},{.284f,.054f,1.806f},kVent);
        b.box({s*.64f,.165f,.35f},{.04f,.029f,1.81f},kYellow,0);
        b.box({s*1.108f,.06f,.31f},{.36f,.264f,1.62f},graphite);
        b.box({s*1.108f,.32f,.31f},{.38f,.038f,1.65f},pearl);
        if (l<4 && s>0) continue;
        const float z=l>=5?.68f:.23f;
        // Shoulder and wrist travel as a rigid articulated tool carrier.
        b.tube({s*1.1f,.345f,z},{s*1.1f,.478f,z},.158f,.13f,carbon);
        b.motion(s*1.1f,.48f,1.14f*s,.16f);
        b.beam({s*1.1f,.48f,z},{s*.886f,.859f,z},.123f,kYellow);
        b.beam({s*.886f,.859f,z},{s*.536f,.731f,z},.103f,zinc);
        b.tube({s*.886f,.859f,z-.094f},{s*.886f,.859f,z+.094f},.092f,.092f,graphite);
        b.tube({s*.536f,.776f,z},{s*.46f,.515f,z},.078f,.025f,carbon);
        b.ball({s*.46f,.505f,z},.032f,glow,8);
        b.still();
    }
    if (l>=3) {
        const float z=l>=5?-.278f:-.47f;
        for (float s : {-1.f,1.f}) b.lattice({1.1f*s,.357f,z},.936f,.232f,.152f,4,.035f,graphite);
        b.box({0,1.286f,z},{2.53f,.14f,.21f},kYellow);
        b.box({0,1.29f,z+.112f},{1.79f,.038f,.024f},carbon);
        b.box({.18f,1.22f,z},{.34f,.263f,.287f},kSteelDark);
        b.beam({.18f,1.23f,z},{.18f,.77f,z},.024f,kGun);
        b.box({.18f,.72f,z},{.145f,.089f,.071f},kYellow);
    }
    if (l>=5) {
        b.walls({0,.723f,-.932f},{1.86f,.363f,.54f},Office,zinc,1,.18f,kRoof);
        b.box({0,1.084f,-.932f},{1.94f,.065f,.62f},pearl);
    }
    if (l>=6) for (float x : {-1.1f,1.1f}) {
        b.beam({x,.358f,1.104f},{x,1.31f,1.104f},.137f,zinc);
        b.box({x,1.297f,.457f},{.164f,.179f,1.55f},graphite);
        b.box({x,1.243f,.457f},{.13f,.056f,1.54f},glow);
    }
    if (l==7) {
        b.truss({-1.1f,1.464f,1.104f},{1.1f,1.464f,1.104f},.24f,9,.035f,zinc);
        b.box({0,1.43f,1.119f},{1.95f,.039f,.071f},glow);
    }
}

void station(Builder& b,T t,int l) {
    pad(b);
    const bool radar=t==T::Radar, sam=t==T::Sam;
    const float h=facilityPivot(t,l), r=radar?.454f:sam?.56f:.495f;
    b.tube({0,.059f,0},{0,h-.129f,0},.864f,r+.125f,graphite,8);
    b.tube({0,h-.166f,0},{0,h-.088f,0},r+.17f,r+.14f,zinc,8);
    b.tube({0,h-.09f,0},{0,h-.028f,0},r+.05f,r+.05f,carbon,20);
    b.tube({0,h-.087f,0},{0,h-.058f,0},r+.054f,r+.054f,kTeam,20,false);
    b.tube({0,h-.03f,0},{0,h,0},r,r,kSteel,20);
    const int braces=l<4?4:8;
    for (int i=0;i<braces;++i) {
        b.enter({},PI/4+i*2*PI/braces);
        b.beam({.822f,.112f,0},{r+.127f,h-.12f,0},.154f,pearl);
        b.box({.802f,.061f,0},{.231f,.133f,.223f},carbon);
        if (!b.coarse) b.box({.902f,.094f,0},{.03f,.052f,.176f},i%2?kTeam:light(l));
        if (l>=6) b.beam({r+.138f,h-.066f,0},{r+.06f,h-.022f,0},.075f,glow);
        b.leave();
    }
    if (radar) {
        block(b,-.486f,.56f,.642f,.445f,.44f,l);
        if (l>=4) block(b,.51f,-.56f,.58f,.371f,.456f,l);
    } else if (sam || l>=5) for (float x : {-.67f,.67f})
        b.box({x,.068f,-.68f},{.37f,.149f,.367f},kVent);
}

void sensor(Builder& b,int l) {
    b.tube({0,0,0},{0,.129f,0},.32f,.26f,graphite,16);
    if (l==2) {
        b.dish({0,.128f,0},.464f,0,.52f);
    } else if (l==4) {
        b.ball({0,.544f,0},.506f,pearl,12);
        if (!b.coarse) for (int i=0;i<12;++i) {
            b.enter({},i*PI/6);
            for (int j=-2;j<3;++j) {
                auto p=[](int k) { return Vector3{.508f*std::cos(k*PI/6),.544f+.508f*std::sin(k*PI/6),0}; };
                b.beam(p(j),p(j+1),.012f,zinc);
            }
            b.leave();
        }
    } else if (l==7) {
        b.ball({0,.57f,0},.286f,curtain,16);
        b.tube({0,.11f,0},{0,.4f,0},.157f,.088f,glow,12);
        for (float angle : {0.f,PI/2}) {
            b.enter({},angle);
            const int n=b.coarse?12:24;
            auto p=[=](int i) { return Vector3{.454f*std::cos(2*PI*i/n),.57f+.454f*std::sin(2*PI*i/n),0}; };
            for (int i=0;i<n;++i) b.beam(p(i),p(i+1),.061f,i%3?pearl:glow);
            b.leave();
        }
    } else {
        const int faces=l==3?1:l==5?2:3;
        b.tube({0,.094f,0},{0,.813f,0},.095f,.061f,kSteelDark,12);
        for (int i=0;i<faces;++i) {
            b.enter({},i*2*PI/faces);
            float w=faces==1?1.2f:faces==2?.85f:.64f, h=faces==1?.47f:.731f;
            float x=faces==1?.097f:faces==2?.178f:.249f;
            b.beam({0,.64f,0},{x,.64f,0},.074f,carbon);
            b.box({x,.211f,0},{.111f,h,w},pearl);
            b.box({x+.061f,.247f,0},{.025f,h-.071f,w-.059f},l>=6?curtain:darkGlass,0);
            if (!b.coarse) {
                for (int k=1;k<5;++k) b.box({x+.076f,.216f+k*h/5,0},{.016f,.012f,w-.065f},zinc,0);
                for (int k=-1;k<=1;++k) b.box({x+.076f,.24f,k*w*.24f},{.016f,h-.06f,.018f},zinc,0);
            }
            b.box({x,.205f+h,0},{.127f,.033f,w*.66f},light(l));
            b.leave();
        }
    }
}

void gun(Builder& b,int l) {
    b.tube({0,0,0},{0,.096f,0},.417f,.39f,carbon,16);
    b.box({-.092f,.07f,0},{.709f,.246f,.585f},graphite,.053f);
    b.box({-.153f,.301f,0},{.529f,.071f,.503f},zinc);
    if (l>=4) for (float s : {-1.f,1.f}) {
        b.box({-.137f,.11f,.311f*s},{.62f,.231f,.139f},pearl,.041f);
        b.box({-.137f,.198f,.386f*s},{.365f,.069f,.019f},kTeam);
    }
    const int n=l==2||l==7?1:l==6?3:2;
    for (int i=0;i<n;++i) {
        const float z=(i-(n-1)*.5f)*.189f;
        b.tube({.177f,.155f,z},{.597f,.155f,z},n==1?.135f:.09f,.077f,carbon,12);
        b.tube({.574f,.155f,z},{1.097f,.155f,z},.056f,.045f,kSteel,12);
        b.tube({.926f,.155f,z},{1.103f,.155f,z},.062f,.068f,kGun,12);
        b.tube({1.1f,.155f,z},{1.108f,.155f,z},.049f,.049f,l==7?glow:kBlack,12);
        if (l>=5) for (float x : {.371f,.453f,.535f})
            b.tube({x,.155f,z},{x+.037f,.155f,z},.096f,.096f,light(l),12);
    }
    if (l>=5) {
        b.box({-.263f,.367f,0},{.19f,.101f,.316f},graphite);
        b.box({-.163f,.396f,0},{.023f,.049f,.263f},glow);
    }
    if (l==7) for (float z : {-.126f,.126f}) {
        b.box({.622f,.079f,z},{.811f,.182f,.09f},pearl,.023f);
        b.box({.65f,.152f,z*1.38f},{.58f,.046f,.025f},glow);
    }
}

void launchRack(Builder& b,int l) {
    b.tube({0,0,0},{0,.13f,0},.444f,.375f,graphite,16);
    b.box({-.101f,.12f,0},{.437f,.212f,.64f},zinc);
    b.tube({0,.31f,-.431f},{0,.31f,.431f},.13f,.13f,carbon);
    const int n=l==2?2:l==3?3:l==4?4:l==5?3:4;
    for (int i=0;i<n;++i) {
        const float z=(i-(n-1)*.5f)*.209f;
        for (int j=0;j<(l>=5?2:1);++j) {
            const float y=.348f+.211f*j;
            auto p=[=](float x) {return Vector3{x,y+.54f*x,z};};
            if (l>=4) b.beam(p(-.406f),p(.319f),.143f,graphite);
            b.tube(p(-.418f),p(.348f),.084f,.084f,pearl,12);
            b.tube(p(.261f),p(.308f),.088f,.088f,l>=6?glow:kRed,12);
            b.tube(p(.348f),p(.551f),.083f,.006f,l==7?curtain:kSteelDark,12);
        }
    }
    if (l==7) {
        b.beam({-.389f,.12f,0},{-.389f,.795f,0},.078f,graphite);
        b.box({-.389f,.795f,0},{.151f,.164f,.567f},zinc);
        b.box({-.31f,.834f,0},{.014f,.088f,.495f},glow);
    }
}
} // namespace

float facilityPivot(gc::BuildingType type,int level) {
    return (type==T::Radar?.73f:type==T::Turret?.466f:.346f)+.047f*(level-2);
}

void facilityHead(Builder& b,gc::BuildingType type,int level) {
    if (type==T::Radar) sensor(b,level);
    else if (type==T::Turret) gun(b,level);
    else if (type==T::Sam) launchRack(b,level);
}

void facilityBody(Builder& b,gc::BuildingType type,int level) {
    switch (type) {
    case T::Power: powerPlant(b,level); break;
    case T::OilPump: oilField(b,level); break;
    case T::Refinery: refinerySite(b,level); break;
    case T::Logistics: depot(b,level); break;
    case T::Repair: workshop(b,level); break;
    case T::Radar: case T::Turret: case T::Sam: station(b,type,level); break;
    case T::Shipyard: case T::AirBase: architecture::hangarRoof(b,type==T::Shipyard,level); break;
    default: break;
    }
}
