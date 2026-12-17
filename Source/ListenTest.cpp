#include "DesktopView.h"
#include <fstream>
#include <iostream>
using namespace deskapp;
int main()try{
    Studio ui;Work work;Sound compare;
    for(int n=1;n<=2;n++){
        std::ifstream f(n==1?"../Samples/Desk.wav":"../Samples/Interference.wav",std::ios::binary);
        Bytes b(std::istreambuf_iterator<char>(f),{});
        ui.opened(decode(b.data(),b.size()),L"Example.wav",n);
        auto& d=ui.d;
        auto output=n==1?process(*d.current,d.selection,ui.plan,d.room,work):
            attenuate(*d.current,d.selection,d.low,d.high,ui.atten,work);
        d.commit(output);
        Span s=n==1?Span{110400,output->n()}:Span{52800,139200};
        for(int mode:{0,1}){
            auto& v=compare.x[0];
            if(v.size())v.resize(v.size()+size_t((mode?.4:.8)*48000));
            std::cout<<"Example "<<n<<(mode?" B ":" A ")<<v.size()/48000.<<" s\n";
            auto& src=(mode?d.current:d.original)->x[0];v.insert(v.end(),src.begin()+s.a,src.begin()+s.b);
        }
    }
    auto bytes=encode(compare,false);
    std::ofstream out("../Samples/Prism-0.15-AB-KO.wav",std::ios::binary);out.write((char*)bytes.data(),bytes.size());
    return out.good()?0:1;
}catch(...){return 1;}
