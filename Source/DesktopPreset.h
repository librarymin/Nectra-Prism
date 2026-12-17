#pragma once
// Same on-disk QTP schema as Plugin.cpp.
struct Preset {uint32_t magic=0x51545034,variant=13;double v[28]{};uint32_t route=0,padding=0;};
static_assert(sizeof(Preset)==240);
static bool validPreset(Preset& f,unsigned bytes){
    if(f.magic!=0x51545034)return false;
    if(bytes==120&&f.variant==5){
        int map[]={0,1,2,3,20,21,17,22,8,23,24,25,12,13};
        Preset n{};
        for(int i=0;i<27;i++)n.v[i]=defaults[0][i];
        for(int i=0;i<14;i++)n.v[map[i]]=f.v[i];
        f=n;
    }else if((bytes==120&&f.variant==6)||(bytes==168&&f.variant==7)){
        if(f.variant==6)std::fill_n(f.v+14,6,0.);
        for(int j=20;j<=26;j++)f.v[j]=defaults[1][j];
        f.variant=11;f.v[27]=0;
    }else if(bytes==224&&f.variant==10){f.variant=11;f.v[27]=0;}else if(bytes==232&&f.variant==11){f.route=0;}
    else if(bytes!=sizeof(f)||f.variant!=13)return false;
    if(bytes<240)f.route=0;
    f.variant=13;
    if(!Route{f.route}.valid()||f.padding)return false;
    for(double v:f.v)if(!std::isfinite(v)||v<0||v>1)return false;
    return true;
}
