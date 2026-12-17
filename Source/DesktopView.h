#pragma once
#include "Precision.h"
#include <cwchar>
namespace deskapp {
constexpr int W=1240,V=790,X=73,Y=302;
constexpr unsigned bg=0x0c1018,panel=0x161e2c,tile=0x222e40,line=0x344157,fg=0xf1f6ff,muted=0xa5b6ce,mint=0x6fe6ca,blue=0xb1a1ff,warm=0xffbd81;
enum Action{No,LoadWav,DeskDemo,ToneDemo,SaveWav,Format,UndoEdit,RedoEdit,ViewAll,ViewSel,
 SelectAll,LearnRoom,Play,Stop,Orig,Edited,Diff,Import,Export,Task,Strength=Task+4,
 Analyze=Strength+3,Render,Notch,Depth,Defaults,Slider=Defaults+1,Quality=Slider+6,Abort,ClearRoom,SelfCheck,HelpDesk,
 ShowAssist,ShowPrecise,ToolId,Radius=ToolId+4,EraseStroke,EraseAll,Margin,Blend,TryEdit,DoEdit,Earlier,Later,ProjectOpen,ProjectSave,ProjectCopy,Autosave,TryAuto,DemoMenu,ToolsMenu,HistoryId};
constexpr int paramIds[]={Keyboard,Mouse,Background,DeClick,Focus,Tail};
struct Hit{
    int id,x,y,w,h;
    bool contains(int u,int v)const{return u>=x&&u<x+w&&v>=y&&v<y+h;}
};
inline Str num(double n,int decimals=0){
    wchar_t s[48]{};std::swprintf(s,48,L"%.*f",decimals,n);return s;
}
inline Str timecode(int n,int sr){
    int t=int(std::round(1000.*n/sr));wchar_t s[32]{};
    std::swprintf(s,32,L"%02d:%02d.%03d",t/60000,t/1000%60,t%1000);return s;
}
struct Studio{
    Document d;Overview graph;Str title,status;Proposal plan;ScanReport report;
    int task=0,power=1,listen=1,atten=24,drag=0,start=0,startY=0;
    bool fp=false,playing=false,busy=false,analyzed=false,proposed=false;
    Region region;
    Str projectName,recoveryInfo=L"자동 저장 켬";
    bool projectDirty=false,recoveryAlert=false;
    bool precise=false;
    int page=0,hover=0;
    bool auditioning=false;
    bool painting()const{return precise&&region.brush();}
    void follow(){page=int(d.index/6)*6;}
    void choose(Tool tool){
        precise=true;region.tool=tool;
        status=tool==Tool::Brush?L"줄일 소리를 그린 뒤 미리 듣기로 확인하세요. 폭 변경은 다음 획부터 적용됩니다.":L"스펙트럼에서 영역을 선택하고 미리 듣기로 확인하세요.";
    }
    Region request()const{
        Region r=region;r.depth=atten;r.low=d.low;r.high=d.high;
        if(r.brush()){require(!r.ink.empty(),L"브러시로 먼저 그려 주세요.");r.span=r.inkBounds(*d.current);}
        else{require(d.band,L"스펙트럼에서 먼저 영역을 선택하세요.");r.span=d.selection;r.clear();}
        return r;
    }
    void point(int x,int y){
        auto& pts=region.ink.back().pts;
        InkPoint p{frame(x),frequency(std::clamp(double(y-Y)/ph,0.,1.),d.current->rate)};
        if(!pts.empty()&&pts.back().sample==p.sample&&pts.back().hz==p.hz)return;
        if(region.points>=8192){status=L"브러시 한도입니다. 현재 획을 먼저 적용하세요.";return;}
        pts.push_back(p);region.points++;
    }
    template<class Canvas>void ink(Canvas& g){
        auto& audio=*d.current;
        for(auto& path:region.ink){
            if(path.pts.empty())continue;
            auto last=path.pts.front();
            for(auto p:path.pts){
                auto row=[&](double hz){return Y+int(std::round(ph*position(std::clamp(hz,0.,audio.rate*.5),audio.rate)));};
                double x1=X+double(last.sample-d.view.a)*pw/d.view.size(),x2=X+double(p.sample-d.view.a)*pw/d.view.size();
                auto a=last,b=p;last=p;
                if(x1>x2){std::swap(x1,x2);std::swap(a,b);}
                if(x1>X+pw||x2<X)continue;
                double l=std::max(x1,double(X)),h=std::min(x2,double(X+pw));
                double f=x1==x2?a.hz:a.hz+(b.hz-a.hz)*(l-x1)/(x2-x1);
                double t=x1==x2?b.hz:a.hz+(b.hz-a.hz)*(h-x1)/(x2-x1);
                for(int offset:{-path.radius,0,path.radius})
                    g.stroke(int(l),row(f+offset),int(h),row(t+offset),offset?mint:fg,offset?1:2);
                if(l==h)g.box(int(l)-1,row(std::max(f,t)+path.radius),3,std::max(2,row(std::min(f,t)-path.radius)-row(std::max(f,t)+path.radius)),mint);
            }
        }
    }
    std::vector<Hit> hits;
    int which(int x,int y)const{for(auto& h:hits)if(h.contains(x,y))return h.id;return No;}
    void refresh(){graph.make(*d.current,d.view);}
    void update(){
        plan=Proposal::make(report,task,power);proposed=true;
        status=plan.count?L"추천값을 확인하세요. 복원 적용 전에는 음원이 바뀌지 않습니다.":L"이 용도에서 뚜렷한 복원 대상을 찾지 못했습니다. 직접 설정하려면 ‘기본값’을 누르세요.";
    }
    void presetDefaults(){
        plan={};plan.k=defaults[task];plan.count=1;proposed=false;
        status=L"용도별 기본값입니다. 슬라이더로 조절하고 ‘복원 적용’을 누르세요.";
    }
    void analyzeDone(ScanReport r,Audio room){
        report=r;analyzed=true;if(!d.manual)d.room=room;update();
    }
    void opened(Audio a,const Str& name,int example){
        d.open(a);region={};page=0;precise=example==2;title=name;listen=1;analyzed=false;task=example==2?3:0;power=1;report={};atten=24;
        presetDefaults();refresh();
        if(example==1){
            d.selection={0,2*a->rate};d.learn();Work w;analyzeDone(scan(*a,a->full(),w),d.room);
            d.cursor=110400;status=L"첫 2초를 잡음 기준으로 설정했습니다. ‘미리 듣기’로 복원 결과를 먼저 확인하세요.";
        }else if(example==2){
            d.selection={86880,103200};d.low=3020;d.high=3570;d.band=true;d.cursor=d.selection.a;
            status=L"간섭음 영역을 선택했습니다. ‘미리 듣기’로 확인하고 ‘적용’을 누르세요.";
        }else status=L"용도를 정하고 ‘분석 및 추천’을 누르세요. 파형을 드래그하면 분석·복원 범위를 좁힐 수 있습니다.";
    }
    int frame(int x)const{return d.view.a+int(std::round(double(std::clamp(x-X,0,pw))*d.view.size()/pw));}
    int at(int i)const{return X+int(std::round(double(i-d.view.a)*pw/d.view.size()));}
    void beginSelect(int x,int y){
        if(painting()&&y>=Y){
            if(region.points>=8192){status=L"브러시를 먼저 적용하세요.";drag=0;return;}
            region.ink.push_back({region.radius,{}});drag=3;point(x,y);return;
        }
        start=frame(x);startY=y;drag=y>=Y?2:1;
    }
    void move(int x,int y,bool finish){
        if(drag==3){
            point(x,y);if(finish)status=L"브러시 "+num(region.ink.size())+L"획  ·  ‘적용’을 누르기 전에는 음원이 바뀌지 않습니다.";
        }else if(drag>=Slider&&drag<Slider+6){
            int id=paramIds[drag-Slider];plan.k[id]=std::round(std::clamp((x-1019)/137.,0.,1.)*100)*.01f;
            proposed=false;status=L"수동 설정입니다. ‘복원 적용’을 눌러 편집 결과에 반영하세요.";
        }else if(drag==1||drag==2){
            int t=frame(x);
            if(std::abs(t-start)<std::max(64,d.view.size()/pw)){
                if(finish){if(d.selection.a!=d.view.a||d.selection.b!=d.view.b)analyzed=false;d.band=false;d.selection=d.view;d.cursor=std::clamp(t,d.view.a,d.view.b-1);}
            }else{
                analyzed=false;d.selection={std::min(t,start),std::max(t,start)};d.cursor=d.selection.a;
                d.band=drag==2&&std::abs(y-startY)>=3;
                if(d.band){
                    auto hz=[&](int v){return frequency(std::clamp((v-Y)/double(ph),0.,1.),d.current->rate);};
                    d.low=hz(std::max(startY,y));d.high=hz(std::min(startY,y));
                }
            }
            status=d.band?L"대역 감쇠는 선택한 주파수에만 적용됩니다. 일반 복원은 선택 시간의 모든 대역을 처리합니다.":L"선택한 시간만 재생·편집합니다. 전체 범위로 돌아가려면 ‘전체 선택’을 누르세요.";
        }
        if(finish)drag=0;
    }
    void changeTask(int t,int k){
        task=t;power=k;if(analyzed)update();else presetDefaults();
    }
    template<class Canvas>void paint(Canvas& g,int percent){
        hits.clear();auto& a=*d.current;int sr=a.rate;
        auto text=[&](int x,int y,int w,int h,Str s,int size=15,unsigned col=fg,int weight=0,int align=0){g.label(x,y,w,h,s,size,col,weight,align);};
        auto button=[&](int id,int x,int y,int w,int h,Str s,int state=0,int size=14){
            unsigned color=state==3?blue:state==2?mint:state==1?0x20474a:state<0?0x171f2c:hover==id?line:tile;
            g.box(x,y,w,h,color,7);
            text(x+2,y,w-4,h,s,size,state>=2?bg:state==1?mint:state<0?0x8193aa:fg,state>0,1);
            if(state>=0)hits.push_back({id,x,y,w,h});
        };
        g.box(0,0,W,V,bg);
        g.box(22,73,W-44,1,tile);
        g.stroke(23,52,40,20,fg,2);g.stroke(40,20,57,52,fg,2);g.stroke(23,52,57,52,fg,2);
        g.stroke(18,42,44,35,mint,2);g.stroke(44,35,65,25,mint,2);g.stroke(44,35,65,35,0x8dbbff,2);g.stroke(44,35,65,45,blue,2);
        text(79,10,130,23,L"NECTRA",11,muted,1);
        text(77,25,120,36,L"Prism",27,fg,1);
        text(159,24,120,29,L"1.0.0 RC1",12,mint,1);
        button(DemoMenu,264,19,95,36,L"예제   ▼");
        button(ToolsMenu,367,19,104,36,L"도움말   ▼");
        g.box(493,22,1,30,line);
        button(UndoEdit,515,19,103,36,L"실행 취소",d.canUndo()?0:-1);
        button(RedoEdit,626,19,103,36,L"다시 실행",d.canRedo()?0:-1);
        button(LoadWav,850,19,111,36,L"WAV 열기");button(Format,969,19,102,36,fp?L"32f  WAV":L"24  PCM");
        button(SaveWav,1079,19,139,36,L"WAV 내보내기",2);
        g.box(22,92,873,628,panel,12);
        text(44,105,276,28,((projectDirty||d.dirty())?L"●  ":L"")+(projectName.empty()?title:projectName),16,fg,1);
        text(44,135,276,21,num(sr/1000.,sr%1000?1:0)+L" kHz   /   "+(a.nc==2?L"Stereo":L"Mono")+L"   /   "+timecode(a.n(),sr),13,muted);
        button(ShowAssist,326,113,97,34,L"자동 복원",precise?0:3);
        button(ShowPrecise,430,113,100,34,L"정밀 편집",precise?3:0);
        button(SelectAll,545,113,101,34,L"전체 선택");button(ViewSel,654,113,103,34,L"선택 확대");button(ViewAll,765,113,108,34,L"전체 보기");
        g.box(X,189,pw,102,bg);
        for(int i=0;i<=8;i++){
            int j=X+pw*i/8;
            g.box(j,189,1,102,line);
            text(j-(i==0?0:i==8?78:39),163,78,21,num((d.view.a+d.view.size()*i/8.)/sr,2)+L" s",12,muted,0,i==0?0:i==8?2:1);
        }
        g.box(X,240,pw,1,line);
        text(28,225,40,25,L"WAV",12,muted,1,1);
        float peak=.02f;for(int i=0;i<pw;i++)peak=std::max({peak,graph.hi[i],-graph.lo[i]});
        for(int j=0;j<pw;j++){
            int u=int(47*graph.hi[j]/peak),v=int(47*graph.lo[j]/peak);
            g.box(X+j,240-u,1,u-v+1,mint);
        }
        g.image(X,Y,pw,ph,graph.rgb);
        for(int hz:{0,100,300,1000,3000,8000,16000}){
            if(hz>sr/2)continue;
            int y=Y+int(ph*position(hz,sr));
            text(24,y-10,41,20,hz>=1000?num(hz/1000.)+L"k":num(hz),12,muted,0,2);
            g.box(X-5,y,5,1,muted);
        }
        int l=std::clamp(at(d.selection.a),X,X+pw),r=std::clamp(at(d.selection.b),X,X+pw);
        if(!painting()&&(d.band||d.selection.size()!=a.n())){
            int top=d.band?Y+int(ph*position(d.high,sr)):189,bt=d.band?Y+int(ph*position(d.low,sr)):Y+ph;
            g.box(l,top,r-l,2,mint);g.box(l,bt-1,r-l,2,mint);g.box(l,top,2,bt-top,mint);g.box(r-1,top,2,bt-top,mint);
        }
        if(painting())ink(g);
        if(d.cursor>=d.view.a&&d.cursor<=d.view.b){
            int u=at(d.cursor);g.box(u,185,1,437,fg);g.box(u-3,185,7,5,fg);
        }
        text(42,632,500,24,painting()?L"브러시    "+num(region.ink.size())+L"획    ·    ±"+num(region.radius)+L" Hz":L"선택    "+timecode(d.selection.a,sr)+L"    –    "+timecode(d.selection.b,sr)+L"     /     "+(d.band?num(d.low)+L" – "+num(d.high)+L" Hz":L"전체 주파수"),14,d.band?mint:muted);
        text(545,632,328,24,painting()?L"드래그로 그리기   ·   우클릭으로 한 획 취소":L"파형은 시간 선택   ·   스펙트럼은 영역 선택",13,muted,0,2);
        button(Play,43,666,100,37,playing?L"처음부터":L"▶   재생",2);
        button(Stop,151,666,74,37,L"■   정지");
        text(247,664,177,40,timecode(d.cursor,sr),22,fg,1);
        for(int j=0;j<3;j++)button(Orig+j,453+j*102,666,96,37,j==0?L"A   원본":j==1?L"B   편집본":L"D   제거음",!auditioning&&listen==j?2:0);
        text(759,665,113,40,auditioning?L"미리 듣는 중":L"Space  재생",13,auditioning?mint:muted,0,2);
        g.box(913,92,305,628,panel,12);
        if(precise){
            bool ready=region.brush()?!region.ink.empty():d.band;
            text(931,105,263,30,L"스펙트럼 정밀 편집",19,fg,1);
            text(931,138,266,24,region.brush()?L"줄일 소리를 따라 그리세요":L"스펙트럼을 대각선으로 드래그하세요",13,muted);
            for(int i=0;i<4;i++)button(ToolId+i,930+139*(i%2),173+39*(i/2),132,32,toolLabel(Tool(i)),i==int(region.tool));
            if(region.brush()){
                button(Radius,930,257,132,31,L"폭  ±"+num(region.radius)+L" Hz");
                button(Depth,1069,257,132,31,L"감쇠  −"+num(atten)+L" dB");
                button(EraseStroke,930,296,132,29,L"한 획 취소",ready?0:-1);
                button(EraseAll,1069,296,132,29,L"모두 지우기",ready?0:-1);
            }else{
                bool smart=region.tool==Tool::Smart,phase=region.tool==Tool::Phase;
                button(smart?Margin:phase?Blend:Depth,930,257,271,32,
                    smart?L"주변 대비 여유    +"+num(region.margin)+L" dB":phase?L"보간 비율    "+num(region.blend)+L"%":L"감쇠량    −"+num(atten)+L" dB");
                text(931,297,270,25,smart?L"앞뒤보다 강한 성분만 줄입니다":phase?L"짧은 끊김에 사용하세요  ·  최대 2초":L"선택한 대역을 일정하게 줄입니다",13,muted);
            }
            button(TryEdit,930,337,132,40,L"▷ 미리 듣기",ready?1:-1);
            button(DoEdit,1069,337,132,40,L"적용",ready?2:-1);
            text(931,383,271,22,L"최대 10초 재생   ·   적용 전에는 원본 유지",13,muted);
            g.box(930,417,271,1,line);
            text(931,429,194,31,L"편집 기록   "+num(d.index)+L" / "+num(d.history.size()),15,fg,1);
            button(Earlier,1132,429,32,29,L"▲",page>0?0:-1);
            button(Later,1169,429,32,29,L"▼",page+6<=int(d.history.size())?0:-1);
            for(int i=0;i<6&&i+page<=int(d.history.size());i++){
                int item=page+i;
                Str caption=item?num(d.evicted+item)+L"    "+d.history[item-1].label+L"   ·   "+num(d.history[item-1].span.a/double(sr),2)+L" s":(d.evicted?L"가장 오래된 상태":L"원본");
                button(HistoryId+item,930,470+i*33,271,28,caption,item==int(d.index),13);
            }
            text(933,673,266,26,L"최대 40단계   ·   "+num(d.used/1048576.,1)+L" / 256 MiB",13,muted);
        }else{
        text(932,104,241,31,L"복원 도우미",20,fg,1);
        text(1107,104,94,31,L"ASSISTANT",12,blue,1,2);
        text(932,138,270,22,analyzed?L"클릭 "+num(report.clicks)+L"    충격 "+num(report.bursts)+L"    험 "+(report.hum?num(report.hum)+L" Hz":L"없음"):L"선택한 시간의 소음을 분석합니다",13,muted);
        const wchar_t* names[]={L"Discord",L"대화",L"기타 DI",L"기록물"};
        for(int i=0;i<4;i++)button(Task+i,930+69*i,171,64,31,names[i],i==task,13);
        for(int i=0;i<3;i++)button(Strength+i,930+92*i,208,87,29,i==0?L"약하게":i==1?L"보통":L"강하게",power==i,13);
        button(Analyze,930,246,181,36,L"분석 및 추천",3);
        button(Defaults,1118,246,83,36,L"기본값");
        g.box(930,296,271,1,line);
        text(931,301,161,30,proposed?L"추천 설정":L"처리 설정",15,fg,1);
        button(Quality,1098,303,103,25,std::array<Str,4>{L"Monitor",L"Balanced",L"HQ",L"Ultra"}[int(std::round(3*plan.k[Mode]))],0,13);
        const wchar_t* modules[]={L"",L"파형",L"타건",L"배경",L"음성",L"발음"};
        Str route=plan.count?L"통합 처리":L"추천 항목 없음";
        if(plan.route.bits){route.clear();for(int i=0;i<plan.route.size();i++){if(i)route+=L" › ";route+=modules[plan.route.id(i)];if(plan.route.off(i))route+=L"–";}}
        if(!plan.route.bits&&plan.count&&(plan.k[Keyboard]>0||plan.k[Mouse]>0))
            route+=sr==48000||sr==44100?L"   ·   타건음 AI 0.21":L"   ·   기본 타건음 모델";
        text(931,331,270,20,route,13,blue);
        const wchar_t* labels[]={L"키보드",L"마우스",L"배경 소음",L"클릭 복원",L"음성 강조",L"잔향 감소"};
        int nodes[]={2,2,3,1,4,4};
        for(int j=0;j<6;j++){
            int y=357+j*28;bool on=plan.count&&active(plan.route,nodes[j]);
            float u=plan.k[paramIds[j]];
            text(931,y,88,23,labels[j],14,on?fg:muted);
            g.box(1019,y+10,137,4,line,2);
            if(on){
                int w=int(137*u);
                if(w)g.box(1019,y+10,w,4,mint,2);
                if(hover==Slider+j||drag==Slider+j)g.box(1010+w,y+3,18,18,mint,9);g.box(1013+w,y+6,12,12,fg,6);hits.push_back({Slider+j,1013,y,150,24});
            }
            text(1160,y,41,23,on?num(u*100)+L"%":L"—",13,on?mint:muted,0,2);
        }
        button(LearnRoom,930,531,103,29,L"잡음 학습",0,13);
        button(ClearRoom,1040,531,161,29,d.room?(d.manual?L"직접 지정  ×":L"자동 추정  ×"):L"잡음 기준 없음",d.room?1:-1,13);
        button(TryAuto,930,570,132,40,L"▷ 미리 듣기",plan.count?1:-1);
        button(Render,1069,570,132,40,d.band?L"전 대역 복원":L"복원 적용",plan.count?2:-1);
        button(Import,930,620,132,28,L"설정 열기",0,13);button(Export,1069,620,132,28,L"설정 저장",plan.count?0:-1,13);
        g.box(930,661,271,1,line);
        button(Depth,930,675,82,31,L"−"+num(atten)+L" dB");
        button(Notch,1019,675,182,31,L"선택 대역 감쇠",d.band?2:-1);
        }
        Str hint;
        switch(hover){
            case TryAuto:case TryEdit:hint=L"미리 듣기   /   최대 10초 재생   ·   편집 기록과 저장할 음원은 그대로 유지됩니다.";break;
            case Render:hint=L"선택한 시간의 전체 주파수를 처리합니다. 특정 대역만 바꾸려면 정밀 편집을 선택하세요.";break;
            case LearnRoom:hint=L"배경 소음만 있는 0.3~10초를 선택하세요. 학습 후 전체 파일이 선택됩니다.";break;
            case Diff:hint=L"처음 연 원본에서 편집본을 뺀 소리입니다. 말소리가 들리면 강도를 낮춰 보세요.";break;
            case Quality:hint=L"누를 때마다 Monitor, Balanced, HQ, Ultra 순으로 바뀝니다.";break;
            case Import:case Export:hint=L"VST3와 공유하는 .qtp 설정입니다. 잡음 기준은 프로젝트에 저장하세요.";break;
            case ProjectSave:hint=L"Ctrl + Shift + S    /    원본, 편집본, 설정, 편집 기록을 함께 저장합니다.";break;
            case SaveWav:hint=L"Ctrl + S    /    듣기 모드와 관계없이 편집본 전체를 WAV 파일로 내보냅니다.";break;
        }
        text(25,727,677,53,hint.empty()?status:hint,14,hint.empty()?muted:mint);
        button(Autosave,710,735,131,36,recoveryInfo,recoveryAlert?0:1,13);
        button(ProjectOpen,857,735,111,36,L"프로젝트 열기",0,13);
        button(ProjectSave,976,735,113,36,L"프로젝트 저장",1,13);
        button(ProjectCopy,1097,735,121,36,L"다른 이름 저장",0,13);
        if(busy){
            hits.clear();g.box(389,316,460,141,bg,12);g.box(391,318,456,137,tile,12);
            text(414,330,320,34,L"처리 중    "+num(percent)+L"%",18,fg,1);
            g.box(414,375,409,5,line);g.box(414,375,409*percent/100,5,mint);
            button(Abort,717,399,106,38,L"취소");
        }
    }
};
} // namespace
