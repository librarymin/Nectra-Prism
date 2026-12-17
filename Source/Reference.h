#pragma once
inline float safe(float v){return std::isfinite(v)?std::clamp(v,-32.f,32.f):0;}
struct BleedProfile{
    uint32_t magic=0x51444238,rate=48000;
    int32_t delay=0;
    float left=0,right=0,amount=.8f;
    bool valid(uint32_t r)const{return magic==0x51444238&&rate==r&&delay>=0&&delay<=4800&&std::abs(left)<=1&&std::abs(right)<=1&&amount>=0&&amount<=1;}
};
static_assert(sizeof(BleedProfile)==24);
struct Bleed {
    float hist[2][8192]{},gain[2]{},target[2]{},audition=0,blend=1;
    int write=0,prev=0,lag=0;
    bool init=true,only=false;
    void reset(){std::memset(hist,0,sizeof(hist));init=true;write=0;blend=1;}
    void set(bool bypass,bool listen,float amount,int delay,float l,float r){
        target[0]=bypass?0:amount*l;target[1]=bypass?0:amount*r;only=listen&&!bypass;
        if(init){gain[0]=target[0];gain[1]=target[1];prev=lag=delay;audition=only;init=false;}
        if(lag!=delay){prev=lag;lag=delay;blend=0;}
    }
    void advance(){
        write=(write+1)&8191;blend=std::min(1.f,blend+1.f/128);
        for(int c=0;c<2;c++)gain[c]+=(target[c]-gain[c])*.008f;
        audition+=(float(only)-audition)*.008f;
    }
    float take(int c,float side,bool active){
        hist[c][write]=side;
        float u=hist[c][(write+8192-prev)&8191],v=hist[c][(write+8192-lag)&8191];
        return active?gain[c]*((1-blend)*u+blend*v):0.f;
    }
};
