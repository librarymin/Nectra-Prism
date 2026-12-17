#pragma once
#include "Assistant.h"
#include "DesktopPreset.h"
#include <vector>
#include <memory>
#include <string>
#include <stdexcept>
#include <cstdio>
namespace deskapp {
using Bytes=std::vector<unsigned char>;
using Vec=std::vector<float>;
using Str=std::wstring;
constexpr size_t byteLimit=128u<<20;
inline void require(bool ok,const wchar_t* why){if(!ok)throw Str(why);}
struct Span{int a=0,b=0;int size()const{return b-a;}};
struct Sound{
    int rate=48000,nc=1;
    Vec x[2];
    int n()const{return int(x[0].size());}
    Span full()const{return {0,n()};}
    void verify(Span s)const{require(0<=s.a&&s.b<=n()&&s.a<s.b,L"시간 범위를 확인하세요.");}
};
using Audio=std::shared_ptr<Sound>;
inline unsigned get(const unsigned char* v,int n){
    unsigned z=0;for(int i=0;i<n;i++)z|=unsigned(v[i])<<(8*i);return z;
}
inline Audio decode(const unsigned char* buf,size_t len){
    const wchar_t* bad=L"손상된 WAV 파일이거나 지원하지 않는 형식입니다.";
    require(len>=44&&len<=byteLimit&&!memcmp(buf,"RIFF",4)&&!memcmp(buf+8,"WAVE",4),bad);
    size_t end=size_t(get(buf+4,4))+8;require(end<=len&&end>=44,bad);
    const unsigned char *fmt=nullptr,*data=nullptr;size_t bytes=0,flen=0;
    for(size_t pos=12;pos+8<=end;){
        auto p=buf+pos;size_t m=get(p+4,4);require(m<=end-pos-8,bad);
        if(!memcmp(p,"fmt ",4)){fmt=p+8;flen=m;}
        if(!memcmp(p,"data",4)&&!data){data=p+8;bytes=m;}
        pos+=8+m+(m&1);
    }
    require(fmt&&flen>=16&&data&&bytes,bad);
    unsigned format=get(fmt,2),nc=get(fmt+2,2),sr=get(fmt+4,4),stride=get(fmt+12,2),bits=get(fmt+14,2);
    if(format==65534){
        static const unsigned char tail[]={0,0,16,0,128,0,0,170,0,56,155,113};
        require(flen>=40&&get(fmt+16,2)>=22&&!memcmp(fmt+28,tail,12),bad);
        format=get(fmt+24,4);
    }
    require((nc==1||nc==2)&&sr>=8000&&sr<=192000&&
        ((format==1&&(bits==16||bits==24||bits==32))||(format==3&&bits==32)),
        L"모노·스테레오 PCM 16/24/32 또는 float32 WAV를 선택하세요.");
    require(stride==nc*(bits/8)&&bytes%stride==0,bad);
    int n=int(bytes/stride);
    require(n<=int(sr)*600&&size_t(n)*nc<=33554432,L"10분 또는 디코딩 용량 128 MiB를 넘습니다. 구간을 나눠 주세요.");
    auto a=std::make_shared<Sound>();a->nc=int(nc);a->rate=int(sr);
    for(unsigned c=0;c<nc;c++)a->x[c].resize(n);
    for(int i=0;i<n;i++)for(unsigned c=0;c<nc;c++,data+=bits/8){
        float x;
        if(format==3)memcpy(&x,data,4);
        else x=float(int32_t(get(data,bits/8)<<(32-bits)))/2147483648.f;
        require(std::isfinite(x)&&std::abs(x)<=32,L"범위를 벗어난 오디오 샘플입니다.");
        a->x[c][i]=x;
    }
    return a;
}
inline Bytes encode(const Sound& a,bool fp){
    int stride=(fp?4:3)*a.nc,sz=a.n()*stride,header=fp?56:44;
    Bytes v(header+sz+(sz&1),0);auto p=v.data();
    auto w=[&](unsigned x,int n){while(n--){*p++=x&255;x>>=8;}};
    auto tag=[&](const char* s){memcpy(p,s,4);p+=4;};
    tag("RIFF");w(unsigned(v.size()-8),4);tag("WAVE");tag("fmt ");w(16,4);
    w(fp?3:1,2);w(a.nc,2);w(a.rate,4);w(a.rate*stride,4);w(stride,2);w(fp?32:24,2);
    if(fp){tag("fact");w(4,4);w(a.n(),4);}
    tag("data");w(sz,4);
    for(int i=0;i<a.n();i++)for(int c=0;c<a.nc;c++){
        float x=a.x[c][i];
        if(fp){memcpy(p,&x,4);p+=4;}
        else w(unsigned(std::clamp(std::lround(double(x)*8388608),-8388608L,8388607L)),3);
    }
    return v;
}
inline Preset preset(const Proposal& q){
    Preset p{};for(int j=2;j<=Mode;j++)p.v[j]=q.k[j];p.v[27]=q.k[NeuralVoice];p.route=q.route.bits;return p;
}
inline Proposal importPreset(const Bytes& v){
    Preset p{};require(v.size()<=sizeof p&&v.size()>=120,L"프리셋 길이 오류");
    memcpy(&p,v.data(),v.size());require(validPreset(p,unsigned(v.size())),L"호환되지 않는 프리셋입니다.");
    Proposal q{};for(int j=2;j<=Mode;j++)q.k[j]=float(p.v[j]);
    q.k[NeuralVoice]=float(p.v[27]);q.route.bits=p.route;q.count=q.route.bits?q.route.size():1;
    return q;
}
struct Work{
    std::atomic<int> pct{0};
    std::atomic<bool> cancel{false};
    void step(int n){pct=n;if(cancel.load())throw Str(L"취소했습니다. 편집 내용은 그대로입니다.");}
};
inline ScanReport scan(const Sound& a,Span s,Work& job){
    a.verify(s);Analyzer meter;meter.start(a.rate,a.nc);
    for(int i=s.a;i<s.b;i+=4096){
        const float* p[]={a.x[0].data()+i,a.nc==2?a.x[1].data()+i:nullptr};
        meter.push(p,std::min(4096,s.b-i));job.step(int(100.*(i-s.a)/s.size()));
    }
    return meter.report();
}
inline Audio cut(const Sound& a,Span s){
    a.verify(s);auto out=std::make_shared<Sound>();out->rate=a.rate;out->nc=a.nc;
    for(int c=0;c<a.nc;c++)out->x[c].assign(a.x[c].begin()+s.a,a.x[c].begin()+s.b);
    return out;
}
inline Audio roomEstimate(const Sound& a,Span s,const ScanReport& r){
    if(r.floor<=-76||r.loud-r.floor<12||r.floor>=-23)return {};
    int size=a.rate/10;
    auto noise=std::make_shared<Sound>();noise->rate=a.rate;noise->nc=a.nc;
    for(int i=s.a;i+size<=s.b&&noise->n()<2*a.rate;i+=size){
        double e=0;
        for(int c=0;c<a.nc;c++)for(int j=i;j<i+size;j++)e+=double(a.x[c][j])*a.x[c][j];
        if(std::abs(Analyzer::db(e/(a.nc*size))-r.floor)>1.6f)continue;
        for(int c=0;c<a.nc;c++)noise->x[c].insert(noise->x[c].end(),a.x[c].begin()+i,a.x[c].begin()+i+size);
    }
    return noise->n()>=3*size?noise:Audio{};
}
inline bool active(Route r,int id){
    if(!r.bits)return true;
    for(int j=0;j<r.size();j++)if(r.id(j)==id)return !r.off(j);
    return false;
}
inline Audio process(const Sound& a,Span s,Proposal q,const Audio& room,Work& job){
    a.verify(s);require(s.size()>=128&&q.count&&q.route.valid()&&q.k[Mix]>0,L"분석 후 설정과 선택 범위를 확인하세요.");
    int m=int(std::round(q.k[Mode]*3)),lag=q.latency(),nc=a.nc;
    auto bank=std::make_unique<Bank>();auto chain=std::make_unique<Chain>();
    if(q.route.bits){chain->prepare(a.rate);chain->reset(m);}
    auto out=std::make_shared<Sound>(a);
    bank->visit(m,[&](auto& core){
        core.prepare(a.rate);core.clean.load({},false);
        float buf[2][4096];float* io[]={buf[0],buf[1]};
        auto run=[&](int n){
            if(q.route.bits)chain->process(core,m,q.route,io,io,nc,n,q.k);
            else core.process(io,io,nc,n,q.k);
        };
        if(q.k[Background]>0&&active(q.route,3)){
            require(room&&room->n()&&room->rate==a.rate&&room->nc==nc,L"잡음만 있는 부분을 0.3초 이상 선택하고 ‘잡음 학습’을 누르거나 배경 소음을 0으로 낮추세요.");
            core.clean.learn();
            for(int i=0;i<a.rate*2.2;i+=4096){
                for(int c=0;c<nc;c++)for(int j=0;j<4096;j++)buf[c][j]=room->x[c][(i+j)%room->n()];
                run(4096);job.step(2);
            }
            require(core.clean.valid,L"무음은 학습할 수 없습니다. 주변 소리가 담긴 구간을 선택하세요.");
            core.reset();if(q.route.bits)chain->reset(m);
        }
        int fade=std::min(s.size()/4,a.rate/250);
        for(int i=0;i<s.size()+lag;i+=4096){
            int count=std::min(4096,s.size()+lag-i);
            for(int c=0;c<nc;c++)for(int j=0;j<count;j++)buf[c][j]=i+j<s.size()?a.x[c][s.a+i+j]:0;
            run(count);
            for(int c=0;c<nc;c++)for(int j=std::max(0,lag-i);j<count;j++){
                int k=i+j-lag;float w=1;
                if(s.a&&k<fade)w=float(k)/fade;
                if(s.b<a.n()&&s.size()-1-k<fade)w=float(s.size()-1-k)/fade;
                float orig=a.x[c][s.a+k];
                out->x[c][s.a+k]=w==1?buf[c][j]:orig+(buf[c][j]-orig)*w;
            }
            job.step(4+int(95.*(i+count)/(s.size()+lag)));
        }
    });
    return out;
}
// Overlap-add only the removed bins. Samples outside the edit remain bit-identical.
struct SpectrumFFT{
    static constexpr int N=2048,H=512;
    using Z=std::complex<float>;
    Z z[N],tw[N/2];int rev[N]{};float win[N];
    SpectrumFFT(){
        for(int i=0;i<N;i++){
            for(int j=0;j<11;j++)rev[i]=rev[i]*2+((i>>j)&1);
            win[i]=.5f-.5f*std::cos(6.28318530718f*i/N);
            if(i<N/2)tw[i]=std::polar(1.f,-6.28318530718f*i/N);
        }
    }
    void fft(bool inv){
        for(int i=0;i<N;i++)if(i<rev[i])std::swap(z[i],z[rev[i]]);
        for(int n=2;n<=N;n*=2)for(int i=0;i<N;i+=n)for(int j=0;j<n/2;j++){
            Z v=tw[j*N/n];v=(inv?std::conj(v):v)*z[i+j+n/2];z[i+j+n/2]=z[i+j]-v;z[i+j]+=v;
        }
    }
    void read(const Vec& v,int at){
        for(int i=0;i<N;i++)z[i]=at+i>=0&&at+i<int(v.size())?v[at+i]*win[i]:0;
        fft(false);
    }
};
inline Audio attenuate(const Sound& a,Span s,double low,double high,int db,Work& job){
    a.verify(s);require(s.size()>=64&&high>low&&db>0&&db<=60,L"스펙트럼에서 더 넓은 영역을 드래그하세요.");
    auto out=std::make_shared<Sound>(a);
    SpectrumFFT f;constexpr int N=f.N,H=f.H;
    float depth=1-std::pow(10.f,-db/20.f),fac[N];
    for(int k=0;k<N;k++){
        double hz=double(std::min(k,N-k))*a.rate/N;
        fac[k]=float(std::clamp(1.+std::min(hz-low,high-hz)*N/(2*a.rate),0.,1.))*depth/(1.5f*N);
    }
    int fade=std::max(1,std::min(s.size()/4,a.rate/200));
    for(int c=0;c<a.nc;c++)for(int i=s.a-N+H;i<s.b;i+=H){
        f.read(a.x[c],i);
        for(int k=0;k<N;k++)f.z[k]*=fac[k];
        f.fft(true);
        for(int j=std::max(i,s.a);j<std::min(i+N,s.b);j++){
            float edge=std::min({1.f,s.a?float(j-s.a)/fade:1.f,s.b<a.n()?float(s.b-1-j)/fade:1.f});
            out->x[c][j]-=edge*f.z[j-i].real()*f.win[j-i];
        }
        job.step(int(100.*(c+double(i-s.a+N)/(s.size()+N))/a.nc));
    }
    return out;
}
inline double frequency(double y,int sr){return 70.*(std::pow(1.+sr/140.,1-y)-1);}
inline double position(double hz,int sr){return 1-std::log1p(hz/70.)/std::log1p(sr/140.);}
inline unsigned palette(float t){
    unsigned colors[]={0x090f1b,0x161c35,0x382958,0x824278,0xd05d69,0xffb568,0xfff6cb};
    float u=std::clamp(t,0.f,.99999f)*6;int i=int(u);unsigned rgb=0;
    for(int k:{0,8,16})rgb|=unsigned(((colors[i]>>k)&255)*(1-u+i)+((colors[i+1]>>k)&255)*(u-i))<<k;
    return rgb;
}
constexpr int pw=800,ph=320;
struct Overview{
    std::vector<unsigned> rgb;
    float hi[pw]{},lo[pw]{};
    void make(const Sound& a,Span view){
        a.verify(view);rgb.resize(pw*ph);SpectrumFFT f;
        int bins[ph+1];for(int y=0;y<=ph;y++)bins[y]=int(std::round(frequency(double(y)/ph,a.rate)*f.N/a.rate));
        for(int j=0;j<pw;j++){
            int l=view.a+int(double(view.size())*j/pw),h=std::max(l+1,view.a+int(double(view.size())*(j+1)/pw));
            hi[j]=lo[j]=0;
            float mag[f.N/2+1]{};
            for(int c=0;c<a.nc;c++){
                auto& x=a.x[c];
                for(int i=l;i<h;i++){hi[j]=std::max(hi[j],x[i]);lo[j]=std::min(lo[j],x[i]);}
                f.read(x,(l+h)/2-f.N/2);
                for(int k=0;k<=f.N/2;k++)mag[k]=std::max(mag[k],std::norm(f.z[k]));
            }
            for(int y=0;y<ph;y++){
                float e=0;
                for(int k=bins[y+1];k<=bins[y];k++)e=std::max(e,mag[k]);
                rgb[y*pw+j]=palette((10*std::log10(e+1.e-9f)-54.18f+98)/89);
            }
        }
    }
};
struct Document{
    Audio original,current,room;
    // Each patch holds the opposite side of an edit. Exchanging it with the
    // live samples makes undo and redo exact, even for overlapping edits.
    struct Patch{
        Span span;
        Vec samples[2];
        Str label;
        uint64_t before,after;
        size_t bytes()const{return sizeof(float)*(samples[0].size()+samples[1].size());}
    };
    std::vector<Patch> history;
    size_t index=0,used=0,evicted=0;
    uint64_t state=0,savedState=0,nextState=0;
    static constexpr size_t limit=256u<<20,steps=40;
    bool canUndo()const{return index>0;}
    bool canRedo()const{return index<history.size();}
    bool dirty()const{return state!=savedState;}
    void markSaved(){savedState=state;}
    Span selection,view;
    double low=0,high=0;
    bool band=false,manual=false;
    int cursor=0;
    void all(){selection=current->full();band=false;cursor=0;low=0;high=current->rate*.5;}
    void open(Audio a){
        original=current=a;room.reset();manual=false;history.clear();
        history.reserve(steps+1);index=used=evicted=0;state=savedState=nextState=0;
        all();view=selection;
    }
    void commit(Audio a,Str label=L"복원"){
        current->verify(selection);
        require(a&&a->rate==current->rate&&a->nc==current->nc&&a->n()==current->n(),L"편집 구간이 일치하지 않습니다.");
        Patch p{};p.span=selection;p.label=std::move(label);p.before=state;p.after=nextState+1;
        for(int c=0;c<current->nc;c++){
            auto& x=current->x[c];
            p.samples[c].assign(x.begin()+selection.a,x.begin()+selection.b);
        }
        while(canRedo()){used-=history.back().bytes();history.pop_back();}
        used+=p.bytes();history.push_back(std::move(p));index++;
        while(history.size()>steps||used>limit){
            used-=history.front().bytes();history.erase(history.begin());evicted++;index--;
        }
        current=std::move(a);state=++nextState;cursor=selection.a;
    }
    void jump(size_t destination){
        if(destination>history.size()||destination==index)return;
        if(current.use_count()!=1)current=std::make_shared<Sound>(*current);
        while(destination!=index){
            bool rewind=destination<index;
            auto& p=history[rewind?index-1:index];
            for(int c=0;c<current->nc;c++)
                std::swap_ranges(p.samples[c].begin(),p.samples[c].end(),current->x[c].begin()+p.span.a);
            state=rewind?p.before:p.after;
            if(rewind)--index;else ++index;
        }
        cursor=selection.a;
    }
    void back(){if(canUndo())jump(index-1);}
    void forward(){if(canRedo())jump(index+1);}
    void learn(){
        current->verify(selection);int sr=current->rate;
        require(selection.size()>=sr*.3&&selection.size()<=sr*10,L"잡음만 담긴 0.3~10초 구간을 선택하세요.");
        auto v=cut(*current,selection);double e=0;
        for(int c=0;c<v->nc;c++)for(float x:v->x[c])e+=x*x;
        require(e>1.e-10*v->n()*v->nc,L"완전한 무음은 학습할 수 없습니다.");
        room=v;manual=true;all();view=selection;
    }
};
inline std::vector<int16_t> monitorAudio(const Document& d,int mode,Span s){
    auto& a=*d.current;a.verify(s);
    int n=int(std::ceil(s.size()*48000./a.rate));
    std::vector<int16_t> pcm(size_t(n)*2);
    for(int j=0;j<n;j++){
        double pos=s.a+j*double(a.rate)/48000;int i=std::min(s.b-1,int(pos)),h=std::min(s.b-1,i+1);
        for(int c=0;c<2;c++){
            int ch=c%a.nc;
            auto read=[&](int k){float x=a.x[ch][k],y=d.original->x[ch][k];return mode==0?y:mode==1?x:y-x;};
            float v=read(i)+float(pos-i)*(read(h)-read(i));
            pcm[2*j+c]=int16_t(std::lround(32767*std::clamp(v,-1.f,1.f)));
        }
    }
    return pcm;
}
} // namespace
