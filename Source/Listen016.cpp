#include "Precision.h"
#include <iostream>
#include <fstream>
using namespace deskapp;
int main(){
    Sound compare;Work w;
    std::ifstream in("../Samples/Interference.wav",std::ios::binary);
    Bytes bytes(std::istreambuf_iterator<char>(in),{});
    auto a=decode(bytes.data(),bytes.size());
    Region r;r.span={86880,103200};r.low=3020;r.high=3570;
    auto chunk=[&](const Sound& x,const char* label){
        auto& v=compare.x[0];
        if(!v.empty())v.resize(v.size()+19200);
        std::cout<<label<<" at "<<v.size()/48000.<<" s\n";
        v.insert(v.end(),x.x[0].begin()+48000,x.x[0].begin()+163200);
    };
    chunk(*a,"Input");chunk(*precisionEdit(*a,r,w),"Smart");
    r.tool=Tool::Brush;r.ink={{300,{{86880,3295},{103200,3295}}}};r.span=r.inkBounds(*a);
    chunk(*precisionEdit(*a,r,w),"Brush");
    auto wav=encode(compare,false);std::ofstream out("../Samples/Prism-0.16-Compare-KO.wav",std::ios::binary);
    out.write((char*)wav.data(),wav.size());return out.good()?0:1;
}
