#pragma once
#include <string>
#include <utility>
#include <vector>
#include <cwchar>
// Frequency display runs only on the window thread. It has no impact on audio latency.
struct Spectrum {
    static constexpr int N=2048, columns=320;
    float level[2][columns]{};
    unsigned last=0,idle=0;
    float peak[2]={-96,-96};
    float windowFn[N]{};
    int reverse[N]{},bins[columns]{};
    std::complex<float> rotation[N]{};
    double cachedRate=0;
    Spectrum(){
        for(auto& row:level)std::fill_n(row,columns,-96.f);
        int j=0;
        for(int i=0;i<N;i++){
            windowFn[i]=float(.5-.5*std::cos(6.28318530718*i/N));reverse[i]=j;
            int bit=N>>1;
            while(bit&&(j&bit)){j^=bit;bit>>=1;}j^=bit;
        }
        for(int len=2;len<=N;len*=2){
            auto step=std::polar(1.f,-6.28318530718f/len);
            std::complex<float> w(1,0);
            for(int k=0;k<len/2;k++){rotation[len/2+k]=w;w*=step;}
        }
    }
    void update(Monitor& m,double sr){
        using Z=std::complex<float>;
        auto end=m.head.load(std::memory_order_acquire);
        if(last==end){
            if(idle>=48||++idle<3)return;
            for(auto& row:level)for(auto& l:row)l=std::max(-96.f,l-6);
            for(auto& l:peak)l=std::max(-96.f,l-3);
            return;
        }
        idle=0;
        last=end;
        if(sr!=cachedRate){
            cachedRate=sr;
            for(int x=0;x<columns;x++)
                bins[x]=std::clamp(int(.5+30*std::pow(20000./30,x/double(columns-1))*N/sr),1,N/2);
        }
        std::array<Z,N> a{};
        for(int c=0;c<2;c++){
            float highest=0;
            for(int i=0;i<N;i++){
                auto& x=m.samples[(end-N+i)%Monitor::size];
                float v=c?x.wet.load(std::memory_order_relaxed):x.raw.load(std::memory_order_relaxed);
                if(!std::isfinite(v))v=0;
                highest=std::max(highest,std::abs(v));
                a[reverse[i]]=Z(v*windowFn[i],0);
            }
            for(int len=2;len<=N;len*=2){
                for(int i=0;i<N;i+=len){
                    for(int k=i;k<i+len/2;k++){
                        Z v=a[k+len/2]*rotation[len/2+k-i];
                        a[k+len/2]=a[k]-v;a[k]+=v;
                    }
                }
            }
            peak[c]=std::max(peak[c]-2.f, std::max(-96.f,20.f*std::log10(highest+1.e-9f)));
            int prev=1;
            for(int x=0;x<columns;x++){
                int b=bins[x];
                float amp=0;
                for(int k=std::min(b,prev);k<=b;k++)amp=std::max(amp,std::abs(a[k]));
                prev=b+1;
                float d=std::clamp(20*std::log10(amp*(4.f/N)+1.e-8f),-96.f,0.f);
                float& l=level[c][x];l+=(d-l)*(d>l?.82f:.28f);
            }
        }
    }
};

// Only intermediate resizes can reuse the last frame. Force a native paint
// on interaction or after the size has been stable for a short interval.
struct ResizePreview {
    uint64_t until=0;
    void resize(uint64_t now,bool hasFrame){until=hasFrame?now+120:0;}
    bool active(uint64_t now) const{return now<until;}
    void clear(){until=0;}
};
struct PrismPanel {
    Processor& p;
    explicit PrismPanel(Processor& proc):p(proc){}
    static constexpr int W=920,H=694;
    bool english=false;
    int page=3;
    Spectrum graph;
    int intent=0,strength=1;
    Preset prior{};
    bool canRecall=false;
    void assistant(bool undo){
        if(undo){
            if(!canRecall)return;
            for(int j=Mix;j<=Mode;j++)set(j,prior.v[j]);
            set(NeuralVoice,prior.v[27]);p.applyRoute(Route{prior.route});canRecall=false;
            return;
        }
        if(p.capture.phase!=Capture::Done)return;
        auto rec=Proposal::make(p.capture.snapshot,intent,strength);
        if(!rec.count)return;
        for(int j=0;j<=Mode;j++)prior.v[j]=p.getParamNormalized(j);
        prior.v[27]=p.getParamNormalized(NeuralVoice);prior.route=p.route().bits;canRecall=true;
        for(int j=Mix;j<=Mode;j++)set(j,rec.k[j]);
        set(NeuralVoice,rec.k[NeuralVoice]);p.applyRoute(rec.route);
    }
    void set(int id,double v,bool single=true){
        v=norm(id,v);
        if(single&&p.handler)p.handler->beginEdit(id);
        p.setParamNormalized(id,v);
        if(p.handler)p.handler->performEdit(id,v);
        if(single&&p.handler)p.handler->endEdit(id);
    }
    void applyPreset(int k){
        p.applyRoute({});
        for(int j=0;j<=Mode;j++)set(j,defaults[k][j]);set(NeuralVoice,defaults[k][NeuralVoice]);page=k==0?3:k==2?2:0;
    }
    bool matches(int k){
        if(p.route().bits)return false;
        if(std::abs(p.param[NeuralVoice]-defaults[k][NeuralVoice])>.001)return false;
        for(int i=2;i<=Mode;i++)if(std::abs(p.param[i]-defaults[k][i])>.0001)return false;
        return true;
    }
    int control(int i){
        static constexpr int group[5][6]={{Background,DeClick,Crackle,Ess,Pop,Adaptive},{Mix,ClipFix,Ceiling,EssHz,AutoHum,LowCut},{Focus,Breath,Mouth,Tail,Squeak,Pick},{Keyboard,Mouse,Protect,Trigger,Bias,Decay},{BleedAmount,Lag,GainL,GainR,-1,-2}};
        return group[page][i];
    }
    using S=std::wstring;
    S tr(const wchar_t* ko,const wchar_t* en)const{return english?en:ko;}
    static S wide(const char* s){return S(s,s+std::strlen(s));}
    static S decimal(double n,int d=0){wchar_t buf[64]{};std::swprintf(buf,64,L"%.*f",d,n);return buf;}
    static std::pair<int,int> constrain(int w,int h,int lastW,int lastH){
        double z=std::abs(double(w-lastW)/W)>=std::abs(double(h-lastH)/H)?double(w)/W:double(h)/H;
        z=std::clamp(z,.8,2.);
        return {int(std::round(W*z)),int(std::round(H*z))};
    }
    enum Action {Language=1,Load,Save,LoadRef,ClearRef,Learn,ClearRoom,Minus,Plus,
        Direct=10,Processed,Removed,Task=20,Tab=30,Quality=40,Integrated=50,Serial,Empty,
        Scan,Apply,Recall,Inspect,Goal=60,Power=70,Add=80,Slot=90,Param=120};
    struct Hit{int id=0,x=0,y=0,w=0,h=0;};
    std::vector<Hit> hits;
    int hover=0,dragging=-1,origin=0,span=0;
    double startValue=0;
    Hit hit(int x,int y)const{
        for(auto r:hits)if(x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h)return r;
        return {};
    }
    void endDrag(){if(dragging>=0){int n=std::exchange(dragging,-1);if(p.handler)p.handler->endEdit(n);}}
    void move(int x){if(dragging>=0)set(dragging,startValue+(x-origin)/double(span),false);}
    int press(int x,int y,bool twice=false,bool fine=false){
        endDrag();
        Hit b=hit(x,y);int id=b.id;
        if(!id)return 0;
        if(id>=Param){
            int n=id-Param;
            if(twice&&!fields[n].steps)set(n,defaults[0][n]);
            else if(fields[n].steps)set(n,1-p.param[n].load());
            else{
                dragging=n;origin=fine?x:b.x+8;span=(b.w-16)*(fine?8:1);
                startValue=fine?p.param[n].load():0;
                if(p.handler)p.handler->beginEdit(n);
                move(x);
            }
            return id;
        }
        auto r=p.route();
        if(id>=Slot){
            int i=(id-Slot)/4;
            if(i<r.size())switch((id-Slot)%4){
                case 0:r.put(i,r.slot(i)^8);break;
                case 1:r.move(i,-1);break;
                case 2:r.move(i,1);break;
                case 3:r.remove(i);break;
            }
            p.applyRoute(r);
        }else if(id>=Add){r.append(id-Add);p.applyRoute(r);}
        else if(id>=Power)strength=id-Power;
        else if(id>=Goal)intent=id-Goal;
        else if(id>=Quality&&id<Quality+4)set(Mode,(id-Quality)/3.);
        else if(id>=Tab&&id<Tab+7)page=id-Tab;
        else if(id>=Task&&id<Task+4)applyPreset(id-Task);
        else switch(id){
            case Direct:case Processed:case Removed:set(Listen,id==Removed);set(Bypass,id==Direct);break;
            case Language:english=!english;break;
            case Learn:p.command=1;break;
            case ClearRoom:p.command=2;break;
            case ClearRef:set(BleedAmount,0);set(GainL,.5);set(GainR,.5);set(Lag,0);break;
            case Minus:case Plus:set(Lag,(std::round(4800*p.param[Lag].load())+(id==Plus?1:-1))/4800.);break;
            case Integrated:p.applyRoute({});break;
            case Serial:p.applyRoute({Route::standard});break;
            case Empty:p.applyRoute({Route::flag});break;
            case Scan:if(p.capture.phase==Capture::Collect||p.capture.phase==Capture::Request)p.capture.cancel();else p.capture.start();break;
            case Apply:assistant(false);break;
            case Recall:assistant(true);break;
            case Inspect:page=5;break;
        }
        hits.clear();hover=0;return id;
    }
    S module(int i)const{
        static const wchar_t* names[]={L"",L"파형 복구",L"키보드 · 마우스",L"잡음 · 험",L"음성 · 잔향",L"디테일 · 기타"};
        return english?wide(moduleLabel[i]):S(names[i]);
    }
    S title(int n)const{
        static const wchar_t* names[]={L"원음",L"제거음",L"처리음 비율",L"배경 잡음",L"클릭 제거",L"지직거림",L"치찰음",L"파열음",L"소음 자동 추적",L"클리핑 복원",L"클리핑 기준",L"치찰음 주파수",L"전원 험 제거",L"저역 컷 28 Hz",L"음성 강조",L"숨소리",L"입소리",L"잔향 감소",L"줄 마찰음",L"피크 어택",L"키보드",L"마우스",L"음성 보호",L"타건 감도",L"소음 기준 보정",L"잔향 시간",L"품질",L"누음 제거",L"참조 지연",L"왼쪽 게인",L"오른쪽 게인",L"신경망 음성"};
        return english?wide(fields[n].label):S(names[n]);
    }
    template<class G>void draw(G& g,bool metersOnly=false){
        constexpr unsigned bg=0x0c1018,card=0x161e2c,raised=0x222e40,edge=0x344157,fg=0xf1f6ff,
          dim=0xa5b6ce,mint=0x6fe6ca,iris=0xb1a1ff,amber=0xffbd81,sky=0x8dbbff;
        auto r=p.route();double sr=p.rate.load();
        auto text=[&](int x,int y,int w,int h,const S& s,int size,unsigned c,int bold=0,int align=0){
            g.label(x,y,w,h,s,size,c,bold,align);
        };
        auto button=[&](int id,int x,int y,int w,int h,const S& s,bool on=false,unsigned c=0x6fe6ca,int size=14){
            if(id)hits.push_back({id,x,y,w,h});
            g.box(x,y,w,h,on?c:!id?card:hover==id?edge:raised,7);
            text(x+2,y,w-4,h,s,size,on?bg:id?fg:dim,1,1);
        };
        int listen=p.param[Bypass]>.5?0:p.param[Listen]>.5?2:1;
        S aud[]={tr(L"원음",L"Bypass"),tr(L"처리음",L"Processed"),tr(L"제거음",L"Removed")};
        if(!metersOnly){
        hits.clear();
        g.box(0,0,W,H,bg);
        g.stroke(22,46,39,15,fg,2);g.stroke(39,15,56,46,fg,2);g.stroke(56,46,22,46,fg,2);
        g.stroke(17,36,43,30,mint,2);g.stroke(43,30,63,20,mint,2);g.stroke(43,30,63,30,sky,2);g.stroke(43,30,63,40,iris,2);
        text(75,6,125,24,L"NECTRA",11,dim,1);text(73,21,120,35,L"Prism",27,fg,1);
        text(158,19,89,30,L"1.0.0 RC1",12,mint,1);
        text(250,12,183,36,decimal(sr/1000,1)+L" kHz    /    "+decimal(p.getLatencySamples()*1000./sr,2)+L" ms",15,fg,1);
        for(int j=0;j<3;j++)button(Direct+j,462+j*111,14,106,34,aud[j],listen==j,j==1?mint:amber);
        button(Language,828,14,72,34,english?L"한국어":L"EN");
        g.box(20,62,880,1,raised);
        for(int k=0;k<4;k++)button(Task+k,20+k*113,75,106,34,wide(presets[k]),matches(k));
        button(Load,480,75,84,34,tr(L"열기",L"Load"));button(Save,570,75,84,34,tr(L"저장",L"Save"));
        bool neural=p.param[NeuralVoice]>.5;
        button(Param+NeuralVoice,675,75,225,34,tr(L"음성 엔진    /    ",L"Voice    /    ")+(neural?L"Neural":L"Classic"),neural,iris);
        }
        g.box(20,122,880,162,card,12);
        text(38,128,350,26,tr(L"주파수 분석    /    왼쪽 또는 모노",L"SPECTRUM    /    LEFT OR MONO"),12,dim,1);
        for(int i=0;i<4;i++){
            int y=162+i*30;g.box(70,y,572,1,raised);
            text(29,y-9,31,18,decimal(-32*i),11,dim,0,2);
        }
        for(int f:{50,100,250,500,1000,2000,5000,10000,20000}){
            int x=70+int(572*std::log(f/30.)/std::log(20000./30));
            g.box(x,162,1,91,raised);text(x-20,255,40,21,f>=1000?decimal(f/1000)+L"k":decimal(f),11,dim,0,1);
        }
        int trace[2][Spectrum::columns]{};
        for(int c=0;c<2;c++){
            unsigned color=c?mint:iris;
            for(int i=0;i<Spectrum::columns;i++)trace[c][i]=162-int(graph.level[c][i]*90/96);
            int top=145+61*c;
            g.box(674,top+9,9,9,color,5);
            text(691,top,69,25,c?tr(L"처리 후",L"Clean"):tr(L"입력",L"Input"),14,color,1);
            text(757,top,124,25,(graph.peak[c]<=-96?S(L"−∞"):decimal(graph.peak[c],1))+L" dBFS",14,graph.peak[c]>=0?amber:fg,1,2);
            for(int j=0;j<35;j++)g.box(674+6*j,top+31,4,12,graph.peak[c]>-60+60*j/35.f?(j>31?amber:color):edge,1);
        }
        g.curves(trace,iris,mint);
        if(!metersOnly){
        float f=p.progress.load();bool hasNoise=!r.bits||r.has(3);
        button(hasNoise?Learn:0,20,296,153,32,tr(L"잡음 학습   2초",L"Learn noise   2 s"));
        button(hasNoise?ClearRoom:0,180,296,80,32,tr(L"초기화",L"Clear"));
        S state=!hasNoise?tr(L"잡음 모듈 없음",L"No noise module"):p.command.load()?tr(L"대기 중",L"Waiting"):f>=0?tr(L"학습 중   ",L"Learning   ")+decimal(100*f)+L"%":p.status<0?tr(L"입력 확인",L"Check input"):p.status==1?(p.param[Adaptive]>.5?tr(L"자동 추적 중",L"Tracking"):tr(L"고정 프로필",L"Fixed profile")):(p.param[Adaptive]>.5?(p.autoProfile?tr(L"자동 추정 중",L"Auto estimate"):tr(L"조용한 구간 대기",L"Waiting for quiet")):tr(L"학습 전",L"No profile"));
        text(275,296,158,32,state,13,p.status<0?amber:mint,1);if(f>=0)g.box(275,325,int(145*f),3,mint);
        }
        for(int j=0;j<2;j++){
            int x=473+218*j,n=page==3?(j?Mouse:Keyboard):(j?Pop:Ess);
            float a=page==3?(j?p.mouse.load():p.keys.load()):(j?p.popMeter.load():p.essMeter.load());
            text(x,296,86,32,title(n),13,dim,1);
            for(int i=0;i<14;i++)g.box(x+90+i*8,307,6,11,graph.idle<3&&i+.5<a*14?(j?iris:mint):edge,2);
        }
        if(metersOnly)return;
        S tabs[]={tr(L"잡음 복원",L"Repair"),tr(L"기본 설정",L"Setup"),tr(L"음성 · 기타",L"Voice"),tr(L"타건 · 클릭",L"Desk"),tr(L"누음 제거",L"Reference"),tr(L"모듈 체인",L"Chain"),tr(L"복원 도우미",L"Assistant")};
        int order[]={3,0,2,1,4,5,6};
        for(int i=0;i<7;i++){
            int t=order[i];button(Tab+t,20+127*i,342,118,35,tabs[t],page==t,iris);
        }
        if(page<5){
            for(int i=0;i<6;i++){
                int x=20+296*(i%3),y=390+96*(i/3),n=control(i);
                g.box(x,y,288,87,card,10);
                if(n<0){
                    button(n==-1?LoadRef:ClearRef,x+14,y+21,260,44,n==-1?tr(L"참조 프로필 열기  .qdb",L"Load reference  .qdb"):tr(L"참조 초기화",L"Reset reference"));continue;
                }
                double v=p.param[n].load(),plain=p.normalizedParamToPlain(n,v);
                unsigned accent=page==3&&i==2?iris:mint;
                if(fields[n].steps){
                    hits.push_back({Param+n,x,y,288,87});
                    text(x+18,y+9,190,32,title(n),16,fg,1);
                    text(x+18,y+42,250,28,n==Adaptive?tr(L"변하는 배경 소리에 적응",L"Follow changing noise"):n==AutoHum?tr(L"50 · 60 Hz와 고조파 추적",L"Track 50 / 60 Hz and harmonics"):tr(L"낮게 울리는 소리 줄이기",L"Reduce low rumble"),13,dim);
                    g.box(x+225,y+16,46,23,v>.5?accent:edge,12);g.box(x+(v>.5?250:229),y+20,15,15,v>.5?bg:fg,8);continue;
                }
                text(x+17,y+9,n==Lag?125:174,30,title(n),15,fg,1);
                if(n==Lag){button(Minus,x+138,y+11,29,25,L"−");button(Plus,x+171,y+11,29,25,L"+");}
                S val=n==Bias||n==Ceiling?decimal(plain,2)+L" dB":n==EssHz?decimal(plain)+L" Hz":n==Decay?decimal(plain,2)+L" s":n==Lag?decimal(plain):n==GainL||n==GainR?decimal(plain,3):decimal(plain)+L"%";
                text(x+190,y+9,81,30,val,16,accent,1,2);
                hits.push_back({Param+n,x+13,y+40,262,40});
                int fill=int(std::round(246*v));
                g.box(x+21,y+57,246,5,edge,3);if(fill)g.box(x+21,y+57,fill,5,accent,3);
                if(hover==Param+n||dragging==n)g.box(x+9+fill,y+48,24,24,accent,12);
                g.box(x+14+fill,y+52,15,15,fg,8);
            }
        }else if(page==5){
            button(Integrated,20,388,108,30,tr(L"통합",L"Integrated"),!r.bits);
            button(Serial,136,388,162,30,tr(L"직렬 전체 연결",L"Serial · all"),r.bits==Route::standard,iris);
            button(Empty,306,388,104,30,tr(L"비우기",L"Empty"),r.bits==Route::flag,iris);
            text(424,388,476,30,tr(L"체인 변경 전 재생을 멈추세요. 꺼진 모듈의 지연도 유지됩니다.",L"Stop playback first. Bypassed slots keep their latency."),13,dim,0,2);
            if(!r.bits){
                g.box(20,430,880,139,card,12);
                text(42,447,833,31,tr(L"통합 모드   /   여러 모듈이 한 번의 주파수 분석을 공유합니다.",L"Integrated   /   Modules share a single analysis window."),17,fg,1);
                text(42,481,833,30,tr(L"통화에는 통합 모드와 Monitor를 함께 사용하세요.",L"Use Integrated with Monitor for a live call."),15,mint);
                text(42,517,833,28,tr(L"순서를 직접 정하려면 직렬 전체 연결을 선택하거나, 비우기를 누른 뒤 모듈을 추가하세요.",L"Choose Serial · all to reorder the modules, or Empty to build your own chain."),14,dim);
            }else{
                for(int i=0;i<5;i++){
                    int y=424+i*30;
                    if(i<r.size()){
                        text(24,y,288,27,decimal(i+1)+L"    "+module(r.id(i))+L"    /    "+decimal(1000.*Route::cost(r.id(i),p.mode())/sr,2)+L" ms",14,r.off(i)?dim:fg,1);
                        button(Slot+i*4,320,y,77,27,r.off(i)?L"OFF":L"ON",!r.off(i));
                        button(i?Slot+i*4+1:0,405,y,65,27,tr(L"위",L"Up"));
                        button(i+1<r.size()?Slot+i*4+2:0,478,y,65,27,tr(L"아래",L"Down"));
                        button(Slot+i*4+3,551,y,84,27,tr(L"삭제",L"Remove"));
                    }
                    button(r.has(i+1)?0:Add+i+1,658,y,242,27,(r.has(i+1)?S(L"✓    "):S(L"+    "))+module(i+1));
                }
            }
        }else{
            for(int i=0;i<4;i++)button(Goal+i,20+116*i,389,110,30,wide(presets[i]),intent==i);
            S strengthLabel[]={tr(L"약하게",L"Light"),tr(L"보통",L"Normal"),tr(L"강하게",L"Strong")};
            for(int i=0;i<3;i++)button(Power+i,548+119*i,389,114,30,strengthLabel[i],strength==i,iris);
            int phase=p.capture.phase.load();
            bool active=phase==Capture::Request||phase==Capture::Collect,ok=false;
            g.box(20,427,880,105,card,10);
            if(phase==Capture::Done){
                auto a=p.capture.snapshot;auto rec=Proposal::make(a,intent,strength);ok=rec.count>0;
                text(37,431,846,26,tr(L"피크  ",L"Peak  ")+decimal(a.peak,1)+L" dBFS      /      "+tr(L"험  ",L"Hum  ")+decimal(a.hum)+L" Hz      /      "+tr(L"클릭  ",L"Clicks  ")+decimal(a.clicks)+tr(L"      /      클리핑  ",L"      /      Flat tops  ")+decimal(a.flat)+tr(L"      /      돌출음  ",L"      /      Bursts  ")+decimal(a.bursts),14,fg);
                if(ok){
                    S route=rec.route.bits?tr(L"직렬   ",L"Serial   "):tr(L"통합   ",L"Integrated   ");
                    for(int i=0;i<rec.route.size();i++)route+=(i?S(L"  ›  "):S())+module(rec.route.id(i));
                    text(37,461,846,28,route+L"     /     "+wide(qualityName[int(std::round(3*rec.k[Mode]))])+L"   "+decimal(rec.latency()*1000./sr,2)+L" ms",14,mint,1);
                    text(37,493,846,29,title(Keyboard)+L" "+decimal(100*rec.k[Keyboard])+L"%     "+title(Background)+L" "+decimal(100*rec.k[Background])+L"%     "+title(Focus)+L" "+decimal(100*rec.k[Focus])+L"%     "+title(Tail)+L" "+decimal(100*rec.k[Tail])+L"%",14,dim);
                }else text(37,472,834,34,a.valid()?tr(L"추천할 변경이 없습니다.",L"No changes recommended."):tr(L"신호가 작습니다. 트랙을 재생하고 다시 분석하세요.",L"Play a louder section and scan again."),16,amber);
            }else{
                text(38,435,835,32,active?tr(L"입력을 분석하고 있습니다.   ",L"Scanning input   ")+decimal(p.capture.percent)+L"%":tr(L"대표 구간을 재생한 뒤 5초 분석을 누르세요.",L"Play a representative section and scan for five seconds."),16,fg,1);
                text(38,468,835,30,tr(L"추천을 적용할 때까지 현재 소리는 그대로 유지됩니다. 잡음 학습은 별도로 진행하세요.",L"Your sound stays unchanged until you apply the suggestion. Learn room noise separately."),14,dim);
                if(active){g.box(38,507,840,5,edge);g.box(38,507,int(8.4*p.capture.percent.load()),5,mint);}
            }
            button(Scan,20,540,214,32,active?tr(L"분석 취소",L"Cancel"):tr(L"5초 분석",L"Scan 5 seconds"),true,iris);
            button(ok?Apply:0,242,540,214,32,tr(L"추천 적용",L"Apply"),ok);
            button(canRecall?Recall:0,464,540,214,32,tr(L"적용 전으로",L"Undo suggestion"));
            button(Inspect,686,540,214,32,tr(L"체인 보기",L"View chain"));
        }
        g.box(20,587,880,1,raised);
        for(int i=0;i<4;i++)button(Quality+i,20+222*i,600,214,34,wide(qualityName[i])+L"    "+decimal(1000.*r.latency(i)/sr,2)+L" ms",i==p.mode());
        bool desk=!r.bits;
        for(int j=0;j<r.size();j++)if(r.id(j)==2&&!r.off(j))desk=true;
        S info=page==4?(p.linked?tr(L"참조 입력 연결됨",L"Reference connected"):tr(L"참조 사이드체인 필요",L"Route a reference bus")):page==3?(!desk?tr(L"타건 모듈 꺼짐",L"Desk slot off"):!(p.param[Keyboard]>0||p.param[Mouse]>0)?tr(L"타건 억제 꺼짐",L"Desk off"):(sr==48000||sr==44100)?L"Desk AI 0.21":L"Desk AI · Base"):tabs[page];
        S tip=page==3?tr(L"제거음에 말소리가 들리면 타건 감도를 낮추거나 음성 보호를 높이세요.",L"Hearing speech in Removed? Reduce sensitivity or raise Voice protection."):page>=5?tr(L"품질이나 체인을 바꾸기 전에 재생을 멈추세요.",L"Stop playback before changing quality or routing."):tr(L"Shift + 드래그로 미세 조절   ·   슬라이더를 두 번 누르면 기본값으로 복원",L"Shift + drag for fine adjustment   ·   Double-click a slider to reset");
        if(hover>=Param&&hover<Param+NeuralVoice)tip=tr(L"Shift + 드래그로 미세 조절   ·   두 번 누르면 Discord 기본값으로 복원",L"Shift + drag for fine adjustment   ·   Double-click for the Discord default");
        if(hover>=Quality&&hover<Quality+4)tip=tr(L"품질 변경 전 재생을 멈추세요. 표시는 플러그인 추가 지연입니다.",L"Stop playback before switching. Latency shown is for the plug-in only.");
        if(hover==Learn)tip=tr(L"말과 타이핑을 멈추고 평소의 배경 소음만 들려주세요.",L"Capture room tone without speech or typing.");
        if(hover==Param+NeuralVoice)tip=tr(L"음성 엔진과 타건음 AI는 별개입니다.",L"The voice engine is independent of Desk AI.");
        if(listen!=1){info=aud[listen];tip=tr(L"통화로 돌아가기 전에 상단의 처리음을 누르세요.",L"Select Processed before returning to your call.");}
        g.box(23,660,8,8,listen==1?mint:amber,4);
        text(39,644,204,38,info,14,listen==1?mint:amber,1);
        text(244,644,654,38,tip,13,dim,0,2);
    }
};
