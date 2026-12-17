#include "DesktopCore.h"
#include <fstream>
#include <iostream>
using namespace deskapp;
#define TEST(x) do{if(!(x)){std::cerr<<"Failed "<<__LINE__<<" "<<#x<<std::endl;std::exit(1);}}while(0)
Bytes read(const char* name){
    std::ifstream f(name,std::ios::binary);TEST(f.good());return Bytes(std::istreambuf_iterator<char>(f),{});
}
Audio wave(const char* path){auto b=read(path);return decode(b.data(),b.size());}
double err(const Sound& a,const Sound& b,int start=0){
    TEST(a.n()==b.n()&&a.nc==b.nc);double e=0;
    for(int c=0;c<a.nc;c++)for(int i=start;i<a.n();i++){double d=a.x[c][i]-b.x[c][i];e+=d*d;}
    return e;
}
int main(int argc,char** argv)try{
    Work job;Document d;auto x=wave("../Samples/Desk.wav");d.open(x);auto ref=wave("../Samples/Desk-Clean.wav");
    auto r=scan(*x,d.selection,job);auto q=Proposal::make(r,0,1);
    TEST(q.desk&&q.noise&&q.latency()==127&&q.k[Keyboard]>.74);
    d.selection={0,96000};d.learn();TEST(d.manual&&d.selection.size()==x->n());
    auto y=process(*x,d.selection,q,d.room,job);d.commit(y);
    double db=10*log10(err(*x,*ref,110400)/err(*y,*ref,110400));TEST(db>4);
    std::cout<<"Discord desk, error reduction vs clean at 2.3 s to end = "<<db<<" dB. Samples "<<x->n()<<std::endl;
    auto ab=wave("../Samples/Nectra-Prism-0.21-AB-KO.wav");
    int off=ab->n()-x->n()+110400;double delta=0;
    for(int i=110400;i<x->n();i++)delta=std::max(delta,std::abs(double(y->x[0][i]-ab->x[0][off+i-110400])));
    std::cout<<"Max deviation vs 0.21 HTML 16-bit comparison = "<<delta<<std::endl;
    TEST(delta<.00004);
    auto qfile=read("../Samples/Assist-Discord.qtp");auto imported=importPreset(qfile);
    TEST(imported.route.bits==q.route.bits&&imported.k[Keyboard]==q.k[Keyboard]);
    auto pp=preset(q);TEST(qfile.size()==sizeof pp);
    TEST(!memcmp(qfile.data(),&pp,sizeof pp));
    auto rr=roomEstimate(*x,x->full(),r);TEST(rr&&rr->n()>=14400);
    for(int t=0;t<3;t++){auto pcm=monitorAudio(d,t,{110400,115200});TEST(pcm.size()==9600&&*std::max_element(pcm.begin(),pcm.end())>0);}
    d.back();TEST(d.current->x[0]==d.original->x[0]&&!d.dirty());d.forward();TEST(d.current->x[0]==y->x[0]&&d.dirty());
    TEST(d.original==x&&d.savedState==0);
    if(argc==2){auto b=encode(*y,true);std::ofstream f(argv[1],std::ios::binary);f.write((char*)b.data(),b.size());TEST(f.good());}
    std::cout<<"Preset binary parity, auto noise, audio monitor A/B/delta, undo and redo pass"<<std::endl;
    auto h=wave("../Samples/Interference.wav"),clean=wave("../Samples/Room-Clean.wav");
    Span sel{86880,103200};auto fixed=attenuate(*h,sel,3020,3570,24,job);
    for(int i=0;i<h->n();i++)if(i<sel.a||i>=sel.b)TEST(h->x[0][i]==fixed->x[0][i]);
    double improved=10*log10(err(*h,*clean)/err(*fixed,*clean));
    std::cout<<"Band attenuation 3020-3570 Hz. Error reduction "<<improved<<" dB, outside selection exact"<<std::endl;TEST(improved>8);
    auto demo=wave("../Samples/Demo.wav");auto report=scan(*demo,demo->full(),job);
    auto plan=Proposal::make(report,3,1);
    TEST(report.hum==60&&report.flat&&plan.route.valid()&&plan.route.has(3));
    auto restored=process(*demo,demo->full(),plan,roomEstimate(*demo,demo->full(),report),job);
    TEST(err(*restored,*demo)>0);std::cout<<"Archive 60 Hz, clicks, flat peaks and serial render pass"<<std::endl;
    for(int sr:{8000,44100,48000,96000,192000})for(int nc:{1,2}){
        Sound a;a.nc=nc;a.rate=sr;
        for(int c=0;c<nc;c++){a.x[c].resize(5001);a.x[c][77]=.786f;a.x[c][230]=-1;a.x[c][4999]=.3f;}
        for(bool fp:{false,true}){
            auto b=encode(a,fp);auto copy=decode(b.data(),b.size());TEST(err(a,*copy)<1e-12&&copy->rate==sr);
            for(size_t n:{size_t(0),size_t(2),size_t(20),b.size()-1}){try{decode(b.data(),n);TEST(false);}catch(const Str&){}}
        }
        if(sr>=44100)for(int m=0;m<=3;m++){
            Proposal empty{};empty.count=1;empty.k[Mix]=1;empty.k[Mode]=m/3.f;
            if(m==2)empty.route.bits=Route::standard;
            auto out=process(a,{15,4800},empty,{},job);
            TEST(out->x[0][4999]==a.x[0][4999]&&out->n()==a.n()&&std::isfinite(err(a,*out)));
            TEST(std::max_element(out->x[0].begin(),out->x[0].end())-out->x[0].begin()==77);
        }
    }
    auto bad=encode(*x,true);std::fill(bad.begin()+56,bad.begin()+60,255);
    try{decode(bad.data(),bad.size());TEST(false);}catch(const Str&){}
    job.cancel=true;try{process(*x,x->full(),q,d.room,job);TEST(false);}catch(const Str&){}
    std::cout<<"5 rates, mono/stereo WAV24/float32, odd sizes, truncated files, invalid float, 4 mode timing, cancellation pass\nPASS\n";
}catch(const Str& e){std::wcerr<<e<<std::endl;return 1;}
