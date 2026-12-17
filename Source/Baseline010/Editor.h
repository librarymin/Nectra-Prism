#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <string>
#include <utility>

// Frequency display runs only on the window thread. It has no impact on audio latency.
struct Spectrum {
    static constexpr int N=2048, columns=320;
    float level[2][columns]{};
    unsigned last=0;
    Spectrum(){for(auto& row:level)std::fill_n(row,columns,-96.f);}
    void update(Monitor& m,double sr){
        using Z=std::complex<float>;
        auto end=m.head.load(std::memory_order_acquire);
        if(last==end)return;
        last=end;
        std::array<Z,N> a{};
        for(int c=0;c<2;c++){
            int j=0;
            for(int i=0;i<N;i++){
                auto& x=m.samples[(end-N+i)%Monitor::size];
                float v=c?x.wet.load(std::memory_order_relaxed):x.raw.load(std::memory_order_relaxed);
                a[j]=Z(v*float(.5-.5*std::cos(6.28318530718*i/N)),0);
                int bit=N>>1;
                while(bit && (j&bit)){j^=bit;bit>>=1;}j^=bit;
            }
            for(int len=2;len<=N;len*=2){
                Z step=std::polar(1.f,-6.28318530718f/len);
                for(int i=0;i<N;i+=len){
                    Z w(1,0);
                    for(int k=i;k<i+len/2;k++){
                        Z v=a[k+len/2]*w;
                        a[k+len/2]=a[k]-v;a[k]+=v;w*=step;
                    }
                }
            }
            int prev=1;
            for(int x=0;x<columns;x++){
                int b=std::clamp(int(.5+30*std::pow(20000./30,x/double(columns-1))*N/sr),1,N/2);
                float amp=0;
                for(int k=std::min(b,prev);k<=b;k++)amp=std::max(amp,std::abs(a[k]));
                prev=b+1;
                float d=std::clamp(20*std::log10(amp*(4.f/N)+1.e-8f),-96.f,0.f);
                float& l=level[c][x];l+=(d-l)*(d>l?.82f:.28f);
            }
        }
    }
};
struct View final:IPlugView {
    REFCOUNT
    BEGIN_QI GIVE(FUnknown,IPlugView) GIVE(IPlugView,IPlugView) END_QI
    Processor& p;
    HWND window=nullptr;
    WNDPROC original=nullptr;
    static constexpr int W=760,H=620;
    int dragging=-1,dragX=0;
    int page=3;
    Spectrum graph;
    explicit View(Processor& proc):p(proc){p.addRef();}
    ~View(){removed();p.release();}
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override{
        return type&&!std::strcmp(type,kPlatformTypeHWND)?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString type) override{
        if(window||!parent||isPlatformTypeSupported(type)!=kResultTrue)return kResultFalse;
        window=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_NOTIFY|WS_CLIPSIBLINGS,0,0,W,H,
                             static_cast<HWND>(parent),nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!window)return kResultFalse;
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
        original=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&dispatch)));
        if(!original){DestroyWindow(window);window=nullptr;return kResultFalse;}
        p.monitor.visible=true;
        SetTimer(window,1,40,nullptr);ShowWindow(window,SW_SHOW);return kResultOk;
    }
    tresult PLUGIN_API removed() override{
        if(window){endDrag();p.monitor.visible=false;KillTimer(window,1);DestroyWindow(window);window=nullptr;}
        return kResultOk;
    }
    tresult PLUGIN_API onWheel(float) override{return kResultFalse;}
    tresult PLUGIN_API onKeyDown(char16,int16,int16) override{return kResultFalse;}
    tresult PLUGIN_API onKeyUp(char16,int16,int16) override{return kResultFalse;}
    tresult PLUGIN_API onFocus(TBool) override{return kResultOk;}
    tresult PLUGIN_API setFrame(IPlugFrame*) override{return kResultOk;}
    tresult PLUGIN_API canResize() override{return kResultFalse;}
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override{
        if(!r)return kInvalidArgument;
        r->right=r->left+W;r->bottom=r->top+H;return kResultOk;
    }
    tresult PLUGIN_API getSize(ViewRect* r) override{
        if(!r)return kInvalidArgument;
        *r=ViewRect(0,0,W,H);return kResultOk;
    }
    tresult PLUGIN_API onSize(ViewRect* r) override{
        if(!r||r->getWidth()!=W||r->getHeight()!=H)return kResultFalse;
        if(window)MoveWindow(window,0,0,W,H,TRUE);
        return kResultOk;
    }
    void set(int id,double v,bool single=true){
        v=norm(id,v);
        if(single&&p.handler)p.handler->beginEdit(id);
        p.setParamNormalized(id,v);
        if(p.handler)p.handler->performEdit(id,v);
        if(single&&p.handler)p.handler->endEdit(id);
    }
    void applyPreset(int k){
        for(int j=0;j<=Mode;j++)set(j,defaults[k][j]);page=k==0?3:k==2?2:0;
    }
    bool matches(int k){
        for(int i=2;i<=Mode;i++)if(std::abs(p.param[i]-defaults[k][i])>.0001)return false;
        return true;
    }
    void filePreset(bool save){
        // Only parameters are portable. Room profiles stay with their DAW session.
        wchar_t path[MAX_PATH]{};
        OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=window;
        o.lpstrFilter=L"Nectra Prism preset (*.qtp)\0*.qtp\0\0";o.lpstrDefExt=L"qtp";
        o.lpstrFile=path;o.nMaxFile=MAX_PATH;
        o.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_EXPLORER|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        if(!(save?GetSaveFileNameW(&o):GetOpenFileNameW(&o)))return;
        Preset f{};
        HANDLE h=CreateFileW(path,save?GENERIC_WRITE:GENERIC_READ,0,nullptr,save?CREATE_ALWAYS:OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        bool ok=h!=INVALID_HANDLE_VALUE;
        if(ok){
            DWORD bytes=0;
            if(save){
                for(int j=0;j<=Mode;j++)f.v[j]=p.getParamNormalized(j);
                ok=WriteFile(h,&f,sizeof(f),&bytes,nullptr)&&bytes==sizeof(f);
            }else{
                ok=ReadFile(h,&f,sizeof(f),&bytes,nullptr)&&validPreset(f,bytes)&&GetFileSize(h,nullptr)==bytes;
                for(int j=0;j<=Mode;j++)ok=ok&&std::isfinite(f.v[j])&&f.v[j]>=0&&f.v[j]<=1;
                if(ok)for(int j=0;j<=Mode;j++)set(j,f.v[j]);
            }
            CloseHandle(h);
        }
        if(!ok)MessageBoxW(window,L"Check the file, permissions and plug-in type.",L"Nectra Prism",MB_ICONWARNING);
    }
    void loadRef(){
        wchar_t path[MAX_PATH]{};
        OPENFILENAMEW o{};o.lStructSize=sizeof(o);o.hwndOwner=window;
        o.lpstrFilter=L"Reference profile (*.qdb)\0*.qdb\0\0";o.lpstrFile=path;o.nMaxFile=MAX_PATH;
        o.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST;
        if(!GetOpenFileNameW(&o))return;
        HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        BleedProfile f{};DWORD got=0;
        bool ok=h!=INVALID_HANDLE_VALUE&&ReadFile(h,&f,sizeof(f),&got,nullptr)&&got==sizeof(f)&&GetFileSize(h,nullptr)==got&&f.valid(uint32(p.rate.load()));
        if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
        if(!ok){MessageBoxW(window,L"Check the profile and sample rate.",L"Nectra Prism",MB_ICONWARNING);return;}
        set(Lag,double(f.delay)/4800);set(GainL,(f.left+1.)*.5);set(GainR,(f.right+1.)*.5);set(BleedAmount,f.amount);
    }
    int control(int i){
        static constexpr int group[5][6]={{Background,DeClick,Crackle,Ess,Pop,Adaptive},{Mix,ClipFix,Ceiling,EssHz,AutoHum,LowCut},{Focus,Breath,Mouth,Tail,Squeak,Pick},{Keyboard,Mouse,Protect,Trigger,Bias,Decay},{BleedAmount,Lag,GainL,GainR,-1,-2}};
        return group[page][i];
    }
    void endDrag(){
        if(dragging<0)return;
        int id=std::exchange(dragging,-1);
        if(GetCapture()==window)ReleaseCapture();
        if(p.handler)p.handler->endEdit(id);
    }
    void move(int x){if(dragging>=0)set(dragging,(x-dragX)/298.,false);}
    void down(int x,int y){
        auto hit=[&](int a,int b,int w,int h=32){return x>=a&&x<a+w&&y>=b&&y<b+h;};
        if(hit(514,16,118))set(Listen,1-p.param[Listen].load());
        if(hit(642,16,94))set(Bypass,1-p.param[Bypass].load());
        for(int k=0;k<4;k++)if(hit(24+122*k,64,114)){applyPreset(k);return;}
        if(hit(522,64,103)){filePreset(false);return;}
        if(hit(633,64,103)){filePreset(true);return;}
        if(hit(24,255,147))p.command=1;
        if(hit(179,255,67))p.command=2;
        for(int i=0;i<5;i++)if(hit(374+73*i,255,70))page=i;
        for(int i=0;i<4;i++)if(hit(24+i*179,521,175)){set(Mode,i/3.);return;}
        for(int i=0;i<6;i++){
            int a=24+(i%2)*362,b=304+70*(i/2),id=control(i);
            if(!hit(a,b,350,62))continue;
            if(id<0){if(id==-1)loadRef();else{set(BleedAmount,0);set(GainL,.5);set(GainR,.5);set(Lag,0);}return;}
            if(id==Lag&&y<b+28){set(Lag,(std::round(4800*p.param[id].load())+(x<a+175?-1:1))/4800.);return;}
            if(fields[id].steps)set(id,1-p.param[id].load());
            else if(hit(a+12,b+26,326,36)){
                dragX=a+24;dragging=id;
                if(p.handler)p.handler->beginEdit(id);
                SetCapture(window);move(x);
            }
        }
        InvalidateRect(window,nullptr,FALSE);
    }
    void tick(){
        graph.update(p.monitor,p.rate.load());
        InvalidateRect(window,nullptr,FALSE);
        if(p.handler&&p.profileEdited.exchange(false)){
            void* extra=nullptr;
            if(p.handler->queryInterface(IComponentHandler2_iid,&extra)==kResultOk && extra){
                auto host=static_cast<IComponentHandler2*>(extra);
                host->setDirty(true);host->release();
            }
        }
    }
    static LRESULT CALLBACK dispatch(HWND w,UINT msg,WPARAM a,LPARAM b){
        auto* self=reinterpret_cast<View*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(!self)return DefWindowProcW(w,msg,a,b);
        switch(msg){
            case WM_ERASEBKGND:return 1;
            case WM_TIMER:self->tick();return 0;
            case WM_PAINT:self->paint();return 0;
            case WM_LBUTTONDOWN:self->down(GET_X_LPARAM(b),GET_Y_LPARAM(b));return 0;
            case WM_MOUSEMOVE:if(a&MK_LBUTTON)self->move(GET_X_LPARAM(b));return 0;
            case WM_CAPTURECHANGED:case WM_LBUTTONUP:self->endDrag();return 0;
            case WM_NCDESTROY:self->p.monitor.visible=false;self->window=nullptr;SetWindowLongPtrW(w,GWLP_USERDATA,0);break;
        }
        return CallWindowProcW(self->original,w,msg,a,b);
    }
    void paint(){
        PAINTSTRUCT ps{};HDC target=BeginPaint(window,&ps);
        HDC dc=CreateCompatibleDC(target);
        HBITMAP bitmap=CreateCompatibleBitmap(target,W,H);
        auto old=SelectObject(dc,bitmap);
        SetBkMode(dc,TRANSPARENT);
        constexpr COLORREF bg=RGB(16,17,26),panel=RGB(11,15,22),line=RGB(44,56,72),
            text=RGB(242,246,253),sub=RGB(168,185,205),amber=RGB(255,190,115),
            accent=RGB(102,234,206),card=RGB(27,36,49),blue=RGB(183,164,252);
        auto rect=[&](int x,int y,int w,int h,COLORREF color,int radius=0){
            HBRUSH brush=CreateSolidBrush(color);
            auto previous=SelectObject(dc,brush);auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
            RoundRect(dc,x,y,x+w+1,y+h+1,radius,radius);
            SelectObject(dc,pen);SelectObject(dc,previous);DeleteObject(brush);
        };
        auto label=[&](int x,int y,int w,const char* s,int size,COLORREF color,int weight=500,UINT align=DT_LEFT){
            HFONT font=CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
            auto prev=SelectObject(dc,font);RECT r{x,y-14,x+w,y+14};
            SetTextColor(dc,color);DrawTextA(dc,s,-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
            SelectObject(dc,prev);DeleteObject(font);
        };
        auto button=[&](int x,int y,int w,const char* t,bool on,COLORREF active){
            rect(x,y,w,32,on?active:line,10);label(x,y+16,w,t,14,on?panel:text,600,DT_CENTER);
        };
        rect(0,0,W,H,bg);
        for(int k=0;k<5;k++){int h=8+7*(2-std::abs(k-2));rect(24+k*6,32-h/2,3,h,RGB(94+k*22,234-k*18,206+k*11),3);}
        label(65,31,215,"Nectra Prism",22,text,700);label(229,32,88,qualityName[p.mode()],15,accent,700);
        char tmp[128]{};double sr=p.rate.load();
        std::snprintf(tmp,sizeof(tmp),"%.1f kHz   /   %.2f ms",sr/1000,p.getLatencySamples()*1000./sr);
        label(305,32,185,tmp,14,sub,600,DT_RIGHT);
        button(514,16,118,"Noise only",p.param[Listen]>.5,amber);
        button(642,16,94,"Bypass",p.param[Bypass]>.5,amber);
        for(int k=0;k<4;k++)button(24+k*122,64,114,presets[k],matches(k),accent);
        button(522,64,103,"Load",false,sub);button(633,64,103,"Save",false,sub);
        rect(24,111,712,130,panel,16);
        label(42,131,290,"0.10 BETA    /    SPECTRUM    /    L OR MONO",12,sub,600);
        rect(554,130,16,2,amber);label(578,131,50,"Input",13,sub);
        rect(636,130,16,2,accent);label(660,131,62,"Clean",13,sub);
        for(int i=0;i<4;i++){
            int y=149+i*22;
            rect(78,y,632,1,line);std::snprintf(tmp,sizeof(tmp),"%d",-32*i);label(34,y,32,tmp,11,sub,400,DT_RIGHT);
        }
        for(int f:{50,100,250,500,1000,2000,5000,10000,20000}){
            int x=78+int(632*std::log(f/30.)/std::log(20000./30));
            rect(x,149,1,66,line);
            std::snprintf(tmp,sizeof(tmp),f>=1000?"%dk":"%d",f>=1000?f/1000:f);
            label(x-20,228,40,tmp,11,sub,400,DT_CENTER);
        }
        for(int c=0;c<2;c++){
            POINT points[Spectrum::columns];
            for(int k=0;k<Spectrum::columns;k++)points[k]={78+632*k/(Spectrum::columns-1),149-int(graph.level[c][k]*66/96)};
            auto pen=CreatePen(PS_SOLID,c?2:1,c?accent:amber);auto prev=SelectObject(dc,pen);
            Polyline(dc,points,Spectrum::columns);SelectObject(dc,prev);DeleteObject(pen);
        }
        float f=p.progress.load();
        button(24,255,147,"Learn noise   2 s",true,blue);
        button(179,255,67,"Clear",false,sub);
        const char* tabs[]={"Repair","Setup","Voice/DI","Desk","Ref"};
        for(int k=0;k<5;k++)button(374+73*k,255,70,tabs[k],page==k,k==2?RGB(223,192,255):blue);
        if(p.command.load())std::snprintf(tmp,sizeof(tmp),"Waiting...");
        else if(f>=0)std::snprintf(tmp,sizeof(tmp),"Learning   %d%%",int(f*100));
        else if(p.status<0)std::snprintf(tmp,sizeof(tmp),"Check input");
        else if(p.status==1)std::snprintf(tmp,sizeof(tmp),"Room: %s",p.param[Adaptive]>.5?"Tracking":"Fixed");
        else std::snprintf(tmp,sizeof(tmp),"No profile");
        label(253,271,119,tmp,13,p.status<0?amber:p.status==1?accent:sub,500);
        if(f>=0)rect(260,286,int(f*105),2,blue);
        for(int i=0;i<6;i++){
            int x=24+(i%2)*362,y=304+70*(i/2),id=control(i);
            if(id<0){
                button(x,y+15,350,id==-1?"Load reference profile (.qdb)":"Reset reference",id==-1,blue);
                continue;
            }
            double v=p.param[id].load(),value=p.normalizedParamToPlain(id,v);
            auto color=page==2?RGB(223,192,255):page==1?blue:accent;
            rect(x,y,350,62,card,15);
            if(fields[id].steps){
                label(x+20,y+21,210,fields[id].label,16,text,600);
                label(x+20,y+43,230,id==Adaptive?"Follow changing noise":id==AutoHum?"Track 50 / 60 Hz and harmonics":"Reduce low rumble",13,sub);
                rect(x+272,y+18,56,26,v>.5?color:line,26);
                rect(x+(v>.5?306:276),y+22,18,18,v>.5?panel:sub,18);
            }else{
                label(x+20,y+19,228,id==Lag?"-1    Reference delay    +1":fields[id].label,15,text,600);
                std::snprintf(tmp,sizeof(tmp),id==Ceiling||id==Bias?"%.2f dB":id==EssHz?"%.0f Hz":id==Decay?"%.2f s":id==Lag?"%.0f smp":id==GainL||id==GainR?"%.3f":"%.0f %%",value);
                label(x+243,y+19,86,tmp,15,color,600,DT_RIGHT);
                rect(x+24,y+41,298,4,line,4);
                if(v>0)rect(x+24,y+41,int(298*v),4,color,4);
                rect(x+17+int(298*v),y+36,14,14,text,14);
            }
        }
        for(int i=0;i<4;i++){
            std::snprintf(tmp,sizeof(tmp),"%s   %.2f ms",qualityName[i],1000.*latencySamples[i]/sr);
            button(24+i*179,521,175,tmp,i==p.mode(),accent);
        }
        label(24,583,325,p.param[Bypass]>.5?"BYPASS    /    Listening to input":p.param[Listen]>.5?"NOISE ONLY    /    Removed audio":page==4?(p.linked?"Reference bus active":"Route a sidechain to Reference"):"Stop playback before changing quality",14,p.param[Bypass]>.5||p.param[Listen]>.5?amber:accent,600);
        for(int j=0;j<2;j++){
            int x=346+j*202;
            label(x,583,86,page==3?(j?"Mouse":"Keyboard"):(j?"Plosives":"Sibilance"),13,sub);
            float a=page==3?(j?p.mouse.load():p.keys.load()):(j?p.popMeter.load():p.essMeter.load());
            for(int k=0;k<12;k++)rect(x+77+k*9,578,6,10,k+.5f<a*12?(j?blue:accent):line,3);
        }
        BitBlt(target,0,0,W,H,dc,0,0,SRCCOPY);
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);EndPaint(window,&ps);
    }
};
IPlugView* Processor::createView(FIDString type){
    if(!type||std::strcmp(type,ViewType::kEditor))return nullptr;
    return new(std::nothrow) View(*this);
}
