#include "Recovery.h"
#include <fstream>
#include <iostream>
#include <thread>
#ifndef _WIN32
#include <sys/wait.h>
#endif
using namespace deskapp;
using namespace deskapp::project;
#define TEST(x) do{if(!(x)){std::cerr<<"FAIL line "<<__LINE__<<" "<<#x<<std::endl;std::exit(1);}}while(0)
Bytes readAll(const Path& p){
    std::ifstream f(p,std::ios::binary);TEST(f.good());return Bytes(std::istreambuf_iterator<char>(f),{});
}
void dump(const Path& p,const Bytes& b){
    std::ofstream o(p,std::ios::binary);o.write((const char*)b.data(),b.size());TEST(o.good());
}
void interrupt(){throw Str(L"Interruption");}
Audio wav(const Path& p){auto bytes=readAll(p);return decode(bytes.data(),bytes.size());}
void checkBad(const Path& p,const Bytes& b){
    dump(p,b);try{auto ignored=load(p);TEST(false);}catch(const Str&){}
}
void checksum(Bytes& b){uint32_t crc=~updateCRC(~0u,b.data(),b.size()-4);memcpy(b.data()+b.size()-4,&crc,4);}
int main(int argc,char**)try{
    auto temp=fs::temp_directory_path()/("prism-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TEST(fs::create_directory(temp));
    auto p=temp/"Portable.prism",bad=temp/"Corrupt.prism";
    Studio u;Work w;
    auto a=wav("../Samples/Desk.wav");
    u.opened(a,L"한글 예제 \U0001F3A4.wav",1);
    auto& d=u.d;
    d.commit(process(*a,d.selection,u.plan,d.room,w),L"타건음 복원");
    auto state1=d.current;
    d.selection={112000,129000};d.band=true;d.low=3020;d.high=3570;
    d.commit(attenuate(*d.current,d.selection,d.low,d.high,12,w),L"대역 감쇠");
    auto state2=d.current;
    d.back();d.view={110000,175000};d.cursor=116000;
    u.choose(Tool::Brush);u.fp=true;u.listen=2;
    u.region.ink={{240,{{115000,3133.5},{118000,3231.9}}},{60,{{127000,3711}}}};
    u.region.points=3;
    auto refBrush=precisionEdit(*d.current,u.request(),w);
    save(p,u);
    auto restored=load(p);auto& v=restored.ui;auto& t=v.d;
    TEST(!t.dirty()&&v.title==u.title&&t.original->x[0]==a->x[0]);
    TEST(t.index==1&&t.canRedo()&&t.canUndo()&&t.current->x[0]==state1->x[0]);
    TEST(t.room->x[0]==d.room->x[0]&&t.manual&&v.plan.k==u.plan.k&&v.analyzed==u.analyzed);
    TEST(t.band&&t.selection.a==112000&&t.view.b==175000&&t.cursor==116000);
    TEST(v.listen==2&&v.region.points==3&&v.region.ink.size()==2&&v.precise&&v.fp);
    TEST(precisionEdit(*t.current,v.request(),w)->x[0]==refBrush->x[0]);
    save(temp/"second.prism",v);TEST(readAll(temp/"second.prism")==readAll(p));
    t.forward();TEST(t.current->x[0]==state2->x[0]&&t.dirty());
    t.jump(0);TEST(t.current->x[0]==a->x[0]);t.jump(1);TEST(!t.dirty());
    std::cout<<"Round trip identical bytes: Korean and non-BMP text, original, current, profile, report, selection, zoom, cursor, pending strokes, undo/redo and render"<<std::endl;
    auto b=readAll(p);
    for(size_t n:{size_t(0),size_t(32),b.size()/2,b.size()-1})checkBad(bad,Bytes(b.begin(),b.begin()+n));
    auto flipped=b;flipped[2000]^=2;checkBad(bad,flipped);
    flipped=b;flipped.push_back(0);checkBad(bad,flipped);
    flipped=b;flipped[8]=99;checksum(flipped);checkBad(bad,flipped);
    flipped=b;flipped[20]=255;flipped[21]=255;checksum(flipped);checkBad(bad,flipped);
    flipped=b;std::fill_n(flipped.end()-12,8,255);checksum(flipped);checkBad(bad,flipped);
    TEST(t.current->x[0]==state1->x[0]);
    try{save(p,u,0,interrupt);TEST(false);}catch(const Str&){}
    TEST(readAll(p)==b);
    std::cout<<"Truncation, corruption, trailing bytes, invalid version, oversized text, non-finite value and interrupted publish rejected"<<std::endl;
    bool fallback=false;save(slot(temp,1),u,1);
    u.d.forward();save(slot(temp,2),u,2);
    auto newer=latest(temp,fallback);TEST(!fallback&&newer.generation==2&&newer.ui.d.current->x[0]==state2->x[0]);
    auto damaged=readAll(slot(temp,2));damaged[5000]^=4;dump(slot(temp,2),damaged);
    auto older=latest(temp,fallback);TEST(fallback&&older.generation==1&&older.ui.d.current->x[0]==state1->x[0]);
    std::cout<<"Two recovery slots: newest valid and corrupt-newest fallback pass"<<std::endl;
#ifndef _WIN32
    pid_t pid=fork();TEST(pid>=0);
    if(pid==0){save(p,u,0,[]{_exit(71);});_exit(99);}
    int status=0;TEST(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==71);
    TEST(readAll(p)==b&&load(p).ui.d.index==1);
    pid=fork();TEST(pid>=0);
    if(pid==0){save(slot(temp,3),u,3);_exit(72);}
    TEST(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==72);
    TEST(latest(temp,fallback).generation==3);
    std::cout<<"Linux forced exit before replacement preserves destination; exit after checkpoint restores revision 3"<<std::endl;
#endif
    Studio snapshot=u;std::thread writer([&]{save(p,snapshot);});u.d.jump(0);writer.join();
    TEST(load(p).ui.d.current->x[0]==state2->x[0]&&u.d.current->x[0]==a->x[0]);
    std::cout<<"Background snapshot independent of undo pass"<<std::endl;
    auto dir=temp/"Auto";fs::create_directory(dir);
    Autosaver saver;saver.touch(100);
    TEST(!saver.begin(dir,u,3099));
    u.drag=2;TEST(!saver.begin(dir,u,3100));u.drag=0;
    TEST(saver.begin(dir,u,3100));u.d.forward();saver.touch(3300);
    saver.settleWriter();TEST(saver.ok&&saver.generation==1&&saver.revision!=saver.checkpoint);
    TEST(latest(dir,fallback).ui.d.index==0);
    TEST(!saver.begin(dir,u,18099)&&saver.begin(dir,u,18100));
    saver.settleWriter();TEST(saver.ok&&saver.generation==2&&saver.revision==saver.checkpoint);
    TEST(!saver.begin(dir,u,60000)&&latest(dir,fallback).ui.d.index==1);
    saver.touch(62000);TEST(saver.begin(dir/"missing",u,66000));saver.settleWriter();
    TEST(!saver.ok&&saver.generation==2&&saver.revision!=saver.checkpoint);
    TEST(saver.begin(dir,u,81000));saver.settleWriter();TEST(saver.ok&&saver.generation==3);
    TEST(latest(dir,fallback).generation==3);saver.reset();
    std::cout<<"Autosave: idle delay, drag deferral, rate limit, two slots, change during write, failure and retry pass"<<std::endl;
    auto stereo=std::make_shared<Sound>(*a);stereo->nc=2;stereo->x[1]=stereo->x[0];stereo->x[1][4]=.3f;
    u.opened(stereo,L"Stereo.wav",0);u.plan=importPreset(readAll("../Samples/Voice-Desk-Serial.qtp"));
    for(int i=0;i<48;i++){
        d.selection={i,i+3};auto k=std::make_shared<Sound>(*d.current);k->x[1][i]=float(i)/100;d.commit(k);
    }
    d.jump(17);save(p,u);auto cycle=load(p);TEST(cycle.ui.plan.route.bits==u.plan.route.bits);
    for(int j:{0,40,12,9,36}){
        d.jump(j);cycle.ui.d.jump(j);TEST(d.current->x[1]==cycle.ui.d.current->x[1]&&cycle.ui.d.evicted==8);
    }
    std::cout<<"Stereo, serial preset and 40 saved revisions after eviction pass"<<std::endl;
    if(argc>1){
        Studio example;example.opened(wav("../Samples/Interference.wav"),L"간섭음 복원 연습.wav",2);
        auto& doc=example.d;auto r=example.request();
        doc.commit(precisionEdit(*doc.current,r,w),L"돌출음 억제");
        r.tool=Tool::Reduce;r.depth=6;
        doc.commit(precisionEdit(*doc.current,r,w),L"추가 대역 감쇠");
        doc.back();doc.view={48000,163200};doc.cursor=doc.selection.a;
        save("../Samples/Prism-0.18-Demo.prism",example);
        auto demo=load("../Samples/Prism-0.18-Demo.prism");
        TEST(demo.ui.d.canRedo()&&demo.ui.d.canUndo()&&demo.ui.d.current->x[0]==doc.current->x[0]);
    }
    fs::remove_all(temp);std::cout<<"PASS"<<std::endl;
}catch(const Str& e){std::wcerr<<e<<std::endl;return 1;}
