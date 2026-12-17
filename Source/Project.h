#pragma once
#include "DesktopView.h"
#include <filesystem>
#include <cstdio>
#include <string>
#include <cerrno>
#include <chrono>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif
namespace deskapp::project {
namespace fs=std::filesystem;
using Path=fs::path;
constexpr size_t maxBytes=544ull<<20;
constexpr wchar_t broken[]=L"프로젝트가 손상되었거나 지원 범위를 넘습니다.";
// Fixed-width little-endian scalars. No pointers, executable data or source paths.
static_assert(sizeof(float)==4&&sizeof(double)==8&&sizeof(int)==4);
static_assert(sizeof(wchar_t)==2||sizeof(wchar_t)==4);
inline uint32_t updateCRC(uint32_t crc,const void* b,size_t n){
    static const auto table=[]{
        std::array<uint32_t,256> t{};
        for(unsigned j=0;j<t.size();j++){
            uint32_t v=j;
            for(int i=0;i<8;i++)v=(v>>1)^((v&1)?0xedb88320u:0);
            t[j]=v;
        }return t;
    }();
    auto p=static_cast<const unsigned char*>(b);
    for(size_t j=0;j<n;j++)crc=(crc>>8)^table[(crc^p[j])&255];
    return crc;
}
inline bool scalar(uint32_t c){
    return c>=32&&c<=0x10ffff&&!(c>=0xd800&&c<=0xdfff);
}
inline std::vector<uint32_t> codepoints(const Str& s){
    std::vector<uint32_t> v;
    for(size_t j=0;j<s.size();j++){
        uint32_t c=s[j];
        if constexpr(sizeof(wchar_t)==2){
            if(c>=0xd800&&c<=0xdbff&&j+1<s.size()){
                uint32_t d=s[j+1];
                if(d>=0xdc00&&d<=0xdfff){++j;c=65536+((c-0xd800)<<10)+(d-0xdc00);}
            }
        }
        v.push_back(scalar(c)?c:0xfffd);
    }
    return v;
}
inline void appendChar(Str& s,uint32_t c){
    require(scalar(c),broken);
    if constexpr(sizeof(wchar_t)==2){
        if(c>=65536){c-=65536;s+=wchar_t(0xd800+(c>>10));c=0xdc00+(c&1023);}
    }
    s+=wchar_t(c);
}
struct Stream{
    FILE* f=nullptr;
    Stream()=default;
    Stream(const Stream&)=delete;
    ~Stream(){if(f)std::fclose(f);}
    void open(const Path& p,bool output){
#ifdef _WIN32
        if(output){
            int fd=_wopen(p.c_str(),_O_WRONLY|_O_CREAT|_O_EXCL|_O_BINARY|_O_NOINHERIT,_S_IREAD|_S_IWRITE);
            if(fd>=0){f=_wfdopen(fd,L"wb");if(!f)_close(fd);}
        }else f=_wfopen(p.c_str(),L"rb");
#else
        f=std::fopen(p.c_str(),output?"wbx":"rb");
#endif
        require(f,output?L"임시 파일을 만들 수 없습니다. 폴더와 권한을 확인하세요.":L"프로젝트를 열 수 없습니다.");
    }
    void finish(){
        require(std::fflush(f)==0,L"프로젝트 저장 실패. 디스크 공간을 확인하세요.");
#ifdef _WIN32
        require(FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(f))))!=0,L"프로젝트를 디스크에 기록하지 못했습니다.");
#else
        require(fsync(fileno(f))==0,L"동기화 실패");
#endif
        FILE* handle=f;f=nullptr;
        require(std::fclose(handle)==0,L"프로젝트 저장을 완료하지 못했습니다.");
    }
};
template<bool reading>struct Archive{
    FILE* f;size_t remaining;uint32_t crc=~0u;
    void bytes(void* p,size_t n){
        require(n<=remaining,broken);remaining-=n;
        if constexpr(reading)require(std::fread(p,1,n,f)==n,broken);
        else require(std::fwrite(p,1,n,f)==n,L"프로젝트를 쓰지 못했습니다. 디스크 공간을 확인하세요.");
        crc=updateCRC(crc,p,n);
    }
    void integer(int& v,int lo,int hi){bytes(&v,4);require(v>=lo&&v<=hi,broken);}
    int count(size_t n,size_t max){
        int v=int(n);integer(v,0,int(max));return v;
    }
    void flag(bool& v){int value=v;integer(value,0,1);if constexpr(reading)v=value!=0;}
    template<class T>void number(T& x,double lo,double hi){
        bytes(&x,sizeof x);require(std::isfinite(x)&&x>=lo&&x<=hi,broken);
    }
    void text(Str& s,size_t max){
        if constexpr(reading){
            int n=count(0,max);s.clear();
            for(int i=0;i<n;i++){uint32_t c=0;bytes(&c,4);appendChar(s,c);}
        }else{
            auto v=codepoints(s);count(v.size(),max);for(auto& c:v)bytes(&c,4);
        }
    }
    void span(Span& s,int n){integer(s.a,0,n-1);integer(s.b,s.a+1,n);}
    void samples(Vec& v,int frames){
        require(size_t(frames)*4<=remaining,broken);
        if constexpr(reading)v.resize(frames);
        require(v.size()==size_t(frames),broken);
        for(size_t j=0;j<v.size();j+=65536){
            auto n=std::min<size_t>(65536,v.size()-j);bytes(v.data()+j,n*4);
            for(size_t i=j;i<j+n;i++)require(std::isfinite(v[i])&&std::abs(v[i])<=1024,broken);
        }
    }
    void sound(Audio& a,int sr,int nc,int n){
        if constexpr(reading){a=std::make_shared<Sound>();a->rate=sr;a->nc=nc;}
        require(a&&a->n()>=0&&a->rate==sr&&a->nc==nc,broken);
        for(int c=0;c<nc;c++)samples(a->x[c],n);
    }
    void document(Studio& ui,uint64_t& generation){
        char magic[8]={'P','R','I','S','M','P','R','J'};bytes(magic,8);
        require(!memcmp(magic,"PRISMPRJ",8),L"Prism 프로젝트 형식이 아닙니다.");
        uint32_t version=1;bytes(&version,4);
        require(version==1,L"지원하지 않는 프로젝트 버전입니다.");
        bytes(&generation,8);require(generation<=(1ull<<60),broken);
        text(ui.title,512);
        require(!ui.title.empty()&&ui.title.find_first_of(L"/\\:*?\"<>|")==Str::npos,broken);
        auto& d=ui.d;int sr=0,n=0,nc=0;
        if constexpr(!reading){sr=d.current->rate;n=d.current->n();nc=d.current->nc;}
        integer(sr,8000,192000);integer(nc,1,2);integer(n,1,std::min(sr*600,33554432/nc));
        sound(d.original,sr,nc,n);
        bool separate=d.current!=d.original;flag(separate);
        if(separate)sound(d.current,sr,nc,n);
        else if constexpr(reading)d.current=d.original;
        int noise=count(d.room?d.room->n():0,sr*10);
        if(noise)sound(d.room,sr,nc,noise);
        flag(d.manual);require(!d.manual||noise>0,broken);
        span(d.selection,n);span(d.view,n);
        integer(d.cursor,0,n);flag(d.band);
        number(d.low,0,sr*.5+.001);number(d.high,0,sr*.5+.001);
        require(!d.band||d.low<d.high,broken);
        // Restore the timeline by position. Patch samples already face the
        // correct direction for the selected undo/redo boundary.
        int evicted=count(d.evicted,100000000),m=count(d.history.size(),Document::steps);
        int at=count(d.index,m);
        if constexpr(reading){
            d.evicted=evicted;d.index=at;d.used=0;d.history.reserve(Document::steps+1);d.history.resize(m);
            d.nextState=m;d.state=d.savedState=at;
        }
        size_t total=0;
        for(int i=0;i<m;i++){
            auto& p=d.history[i];span(p.span,n);text(p.label,96);
            total+=size_t(p.span.size())*nc*4;require(total<=Document::limit,broken);
            for(int c=0;c<nc;c++)samples(p.samples[c],p.span.size());
            if constexpr(reading){p.before=i;p.after=i+1;}
        }
        if constexpr(reading)d.used=total;
        integer(ui.task,0,3);integer(ui.power,0,2);integer(ui.listen,0,2);
        integer(ui.atten,6,48);require(ui.atten==6||ui.atten==12||ui.atten==24||ui.atten==48,broken);
        flag(ui.fp);flag(ui.precise);flag(ui.proposed);flag(ui.analyzed);
        auto& p=ui.plan;
        for(auto& x:p.k)number(x,0,1);
        bytes(&p.route.bits,4);require(p.route.valid(),broken);
        integer(p.count,0,5);flag(p.noise);flag(p.desk);
        auto& z=ui.report;
        integer(z.samples,0,n);integer(z.hum,0,60);require(!z.hum||z.hum==50||z.hum==60,broken);
        for(auto* v:{&z.clicks,&z.flat,&z.bursts,&z.harsh,&z.boom,&z.windows})integer(*v,0,n);
        number(z.rate,8000,192000);number(z.peak,-150,100);number(z.floor,-150,100);number(z.loud,-150,100);
        number(z.clip,0,1024);require(!ui.analyzed||(z.samples>0&&z.rate==sr),broken);
        auto& r=ui.region;int tool=int(r.tool);integer(tool,0,3);
        if constexpr(reading)r.tool=Tool(tool);
        integer(r.radius,1,2000);integer(r.margin,0,12);integer(r.blend,0,100);
        int lines=count(r.ink.size(),8192);
        if constexpr(reading)r.ink.resize(lines);
        int used=0;
        for(auto& stroke:r.ink){
            integer(stroke.radius,1,2000);
            int len=count(stroke.pts.size(),8192-used);require(len>0,broken);used+=len;
            if constexpr(reading)stroke.pts.resize(len);
            for(auto& pt:stroke.pts){integer(pt.sample,0,n);number(pt.hz,0,sr*.5+.001);}
        }
        if constexpr(reading)r.points=used;
        uint32_t check=~crc;
        if constexpr(reading){
            require(remaining==4,broken);uint32_t stored=0;
            require(std::fread(&stored,1,4,f)==4&&stored==check&&std::fgetc(f)==EOF,broken);
            ui.follow();ui.drag=0;ui.playing=ui.busy=false;
        }else require(std::fwrite(&check,1,4,f)==4,L"검사값을 저장하지 못했습니다.");
    }
};
struct Loaded{Studio ui;uint64_t generation=0;};
inline Loaded load(const Path& path){
    Stream in;in.open(path,false);
    require(!std::fseek(in.f,0,SEEK_END),broken);long length=std::ftell(in.f);
    require(length>24&&size_t(length)<=maxBytes,broken);std::rewind(in.f);
    Loaded data;Archive<true>{in.f,size_t(length)}.document(data.ui,data.generation);return data;
}
inline void publish(const Path& tmp,const Path& dest){
#ifdef _WIN32
    require(MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0,
            L"프로젝트를 교체할 수 없습니다. 기존 파일을 유지합니다.");
#else
    require(!std::rename(tmp.c_str(),dest.c_str()),L"프로젝트 파일 교체 실패");
#endif
}
// A failed write never truncates the last working project.
inline void save(const Path& dest,Studio& ui,uint64_t generation=0,void(*beforePublish)()=nullptr){
    auto tmp=dest;tmp+=".tmp-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    bool own=false;
    try{
        Stream out;out.open(tmp,true);own=true;
        Archive<false>{out.f,maxBytes-4}.document(ui,generation);out.finish();
        if(beforePublish)beforePublish();
        publish(tmp,dest);
    }catch(...){
        if(own){std::error_code ec;fs::remove(tmp,ec);}
        throw;
    }
}
inline Path slot(const Path& folder,uint64_t generation){
    return folder/(generation%2?"Recovery-A.prism":"Recovery-B.prism");
}
inline bool existsFile(const Path& p){std::error_code ec;return fs::is_regular_file(p,ec);}
inline bool hasBackup(const Path& dir){return existsFile(slot(dir,0))||existsFile(slot(dir,1));}
inline Loaded latest(const Path& dir,bool& fallback){
    fallback=false;
    auto generation=[&](const Path& p){
        uint64_t g=0;
        try{Stream s;s.open(p,false);if(std::fseek(s.f,12,SEEK_SET)||std::fread(&g,8,1,s.f)!=1)g=0;}catch(...){}
        return g;
    };
    Path a=slot(dir,1),b=slot(dir,0);
    if(generation(a)<generation(b))std::swap(a,b);
    for(auto& p:{a,b}){
        if(!existsFile(p))continue;
        try{auto data=load(p);require(data.generation>0&&slot(dir,data.generation)==p,broken);return data;}
        catch(const Str&){fallback=true;}
    }
    throw Str(L"유효한 복구본을 찾지 못했습니다. 기존 파일은 그대로 보존합니다.");
}
} // namespace deskapp::project
