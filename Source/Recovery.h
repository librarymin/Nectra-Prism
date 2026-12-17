#pragma once
#include "Project.h"
#include <thread>
namespace deskapp::project {
// Only the owner thread updates revisions. The writer captures an independent
// history and shares immutable audio buffers. Document::jump uses copy on write.
struct Autosaver{
    uint64_t revision=0,checkpoint=0,writing=0,generation=0,lastChange=0,lastAttempt=0;
    std::thread io;
    std::atomic<bool> done{false};
    bool ok=false;
    ~Autosaver(){if(io.joinable())io.join();}
    void touch(uint64_t now){++revision;lastChange=now;}
    void settleWriter(){
        if(!io.joinable())return;
        io.join();
        if(ok){++generation;checkpoint=writing;}
    }
    void reset(){
        settleWriter();generation=revision=checkpoint=writing=lastChange=lastAttempt=0;
    }
    bool begin(const Path& folder,const Studio& ui,uint64_t now){
        if(io.joinable()||ui.busy||ui.drag||revision==checkpoint||
           (lastAttempt&&now-lastAttempt<15000)||now-lastChange<3000)return false;
        lastAttempt=now;done=false;ok=false;writing=revision;
        auto snap=std::make_shared<Studio>(ui);
        auto seq=generation+1;auto dest=slot(folder,seq);
        io=std::thread([this,snap,seq,dest]{
            try{save(dest,*snap,seq);ok=true;}catch(...){ok=false;}
            done=true;
        });
        return true;
    }
};
}
