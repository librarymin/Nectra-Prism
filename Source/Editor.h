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

#include "Panel.h"
struct PluginCanvas{
    HDC dc=nullptr;
    HBITMAP image=nullptr;
    HGDIOBJ initial=nullptr;
    int pixelsX=0,pixelsY=0;
    bool valid=false;
    HPEN thick=nullptr;unsigned penColor=0;
    HFONT fonts[2][32]{};
    PluginCanvas()=default;
    PluginCanvas(const PluginCanvas&)=delete;
    PluginCanvas& operator=(const PluginCanvas&)=delete;
    ~PluginCanvas(){release();}
    void release(){
        if(dc&&initial)SelectObject(dc,initial);
        if(dc)DeleteDC(dc);
        if(image)DeleteObject(image);
        if(thick)DeleteObject(thick);
        for(auto& row:fonts)for(auto& font:row)if(font){DeleteObject(font);font=nullptr;}
        dc=nullptr;image=nullptr;initial=nullptr;thick=nullptr;
        valid=false;pixelsX=pixelsY=0;
    }
    bool prepare(HDC screen,int w,int h){
        if(dc&&image&&pixelsX==w&&pixelsY==h)return true;
        if(!dc)dc=CreateCompatibleDC(screen);
        if(!dc)return false;
        auto next=CreateCompatibleBitmap(screen,w,h);if(!next)return false;
        auto old=SelectObject(dc,next);
        if(!old||old==HGDI_ERROR){DeleteObject(next);return false;}
        if(image)DeleteObject(image);else initial=old;
        image=next;pixelsX=w;pixelsY=h;valid=false;return true;
    }
    bool stretch(HDC to,int w,int h){
        if(!valid)return false;
        int prev=SetStretchBltMode(to,COLORONCOLOR);
        auto ok=StretchBlt(to,0,0,w,h,dc,0,0,pixelsX,pixelsY,SRCCOPY);
        if(prev)SetStretchBltMode(to,prev);
        return ok!=0;
    }
    void curves(const int (&ys)[2][Spectrum::columns],unsigned raw,unsigned clean){
        constexpr int n=Spectrum::columns;
        POINT pts[2][n+2]{};
        for(int c=0;c<2;c++)for(int k=0;k<n;k++)
            pts[c][k]={70+572*k/(n-1),ys[c][k]};
        pts[1][n]={642,252};pts[1][n+1]={70,252};
        auto oldB=SelectObject(dc,GetStockObject(DC_BRUSH));
        auto oldP=SelectObject(dc,GetStockObject(NULL_PEN));
        SetDCBrushColor(dc,color(0x1b353d));Polygon(dc,pts[1],n+2);
        SelectObject(dc,oldB);
        SelectObject(dc,GetStockObject(DC_PEN));SetDCPenColor(dc,color(raw));Polyline(dc,pts[0],n);
        if(!thick||penColor!=clean){
            if(thick)DeleteObject(thick);
            thick=CreatePen(PS_SOLID,2,color(clean));penColor=clean;
        }
        if(thick)SelectObject(dc,thick);else SetDCPenColor(dc,color(clean));
        Polyline(dc,pts[1],n);SelectObject(dc,oldP);
    }
    COLORREF color(unsigned c){return RGB(c>>16,(c>>8)&255,c&255);}
    void label(int x,int y,int w,int h,std::wstring s,int sz,unsigned rgb,int bold,int align){
        HFONT& font=fonts[bold][sz];
        if(!font)font=CreateFontW(-sz,0,0,0,bold?FW_BOLD:FW_NORMAL,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Malgun Gothic");
        auto old=SelectObject(dc,font);SetTextColor(dc,color(rgb));
        RECT r{x,y,x+w,y+h};
        DrawTextW(dc,s.c_str(),int(s.size()),&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|
            (align==2?DT_RIGHT:align?DT_CENTER:DT_LEFT));SelectObject(dc,old);
    }
    void box(int x,int y,int w,int h,unsigned rgb,int radius=0){
        if(w<=0||h<=0)return;
        auto brush=GetStockObject(DC_BRUSH);SetDCBrushColor(dc,color(rgb));
        if(radius){
            auto b=SelectObject(dc,brush),p=SelectObject(dc,GetStockObject(NULL_PEN));
            RoundRect(dc,x,y,x+w,y+h,2*radius,2*radius);
            SelectObject(dc,p);SelectObject(dc,b);
        }else{RECT r{x,y,x+w,y+h};FillRect(dc,&r,(HBRUSH)brush);}
    }
    void stroke(int x,int y,int x2,int y2,unsigned rgb,int w){
        auto pen=GetStockObject(DC_PEN);
        if(w>1){
            if(!thick||rgb!=penColor){
                if(thick)DeleteObject(thick);
                thick=CreatePen(PS_SOLID,2,color(rgb));penColor=rgb;
            }
            if(thick)pen=thick;
        }else SetDCPenColor(dc,color(rgb));
        auto old=SelectObject(dc,pen);
        MoveToEx(dc,x,y,nullptr);LineTo(dc,x2,y2);SelectObject(dc,old);
    }
};
struct View final:IPlugView,PrismPanel {
    REFCOUNT
    BEGIN_QI GIVE(FUnknown,IPlugView) GIVE(IPlugView,IPlugView) END_QI
    int width=W,height=H;
    HWND window=nullptr;
    WNDPROC original=nullptr;
    PluginCanvas canvas;
    ResizePreview preview;
    bool fullPaint=true,metersDirty=true;
    void invalidateAll(){
        fullPaint=true;if(window)InvalidateRect(window,nullptr,FALSE);
    }
    explicit View(Processor& proc):PrismPanel(proc){p.addRef();}
    ~View(){removed();p.release();}
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override{
        return type&&!std::strcmp(type,kPlatformTypeHWND)?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent,FIDString type) override{
        if(window||!parent||isPlatformTypeSupported(type)!=kResultTrue)return kResultFalse;
        window=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_NOTIFY|WS_CLIPSIBLINGS,0,0,width,height,
                             static_cast<HWND>(parent),nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!window)return kResultFalse;
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
        original=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&dispatch)));
        if(!original){DestroyWindow(window);window=nullptr;return kResultFalse;}
        fullPaint=true;preview.clear();p.monitor.visible=true;
        SetTimer(window,1,40,nullptr);ShowWindow(window,SW_SHOW);return kResultOk;
    }
    tresult PLUGIN_API removed() override{
        if(window){endDrag();p.monitor.visible=false;KillTimer(window,1);DestroyWindow(window);window=nullptr;}
        canvas.release();preview.clear();fullPaint=true;
        return kResultOk;
    }
    tresult PLUGIN_API onWheel(float) override{return kResultFalse;}
    tresult PLUGIN_API onKeyDown(char16,int16,int16) override{return kResultFalse;}
    tresult PLUGIN_API onKeyUp(char16,int16,int16) override{return kResultFalse;}
    tresult PLUGIN_API onFocus(TBool) override{return kResultOk;}
    tresult PLUGIN_API setFrame(IPlugFrame*) override{return kResultOk;}

    tresult PLUGIN_API canResize() override{return kResultTrue;}
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override{
        if(!r)return kInvalidArgument;
        auto wh=constrain(r->getWidth(),r->getHeight(),width,height);
        r->right=r->left+wh.first;r->bottom=r->top+wh.second;return kResultOk;
    }
    tresult PLUGIN_API getSize(ViewRect* r) override{
        if(!r)return kInvalidArgument;
        *r=ViewRect(0,0,width,height);return kResultOk;
    }
    tresult PLUGIN_API onSize(ViewRect* r) override{
        if(!r||r->getWidth()<=0||r->getHeight()<=0||r->getWidth()>4096||r->getHeight()>4096)return kResultFalse;
        if(width==r->getWidth()&&height==r->getHeight())return kResultOk;
        width=r->getWidth();height=r->getHeight();
        preview.resize(GetTickCount64(),canvas.valid);
        if(window){MoveWindow(window,0,0,width,height,FALSE);invalidateAll();}
        return kResultOk;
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
                f.v[27]=p.getParamNormalized(NeuralVoice);f.route=p.route().bits;
                ok=WriteFile(h,&f,sizeof(f),&bytes,nullptr)&&bytes==sizeof(f);
            }else{
                ok=ReadFile(h,&f,sizeof(f),&bytes,nullptr)&&validPreset(f,bytes)&&GetFileSize(h,nullptr)==bytes;
                for(int j=0;j<=Mode;j++)ok=ok&&std::isfinite(f.v[j])&&f.v[j]>=0&&f.v[j]<=1;
                if(ok){for(int j=0;j<=Mode;j++)set(j,f.v[j]);set(NeuralVoice,f.v[27]);p.applyRoute(Route{f.route});}
            }
            CloseHandle(h);
        }
        if(!ok)MessageBoxW(window,english?L"Check the file, permissions and plug-in type.":L"파일 형식과 접근 권한을 확인하세요.",L"Nectra Prism",MB_ICONWARNING);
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
        if(!ok){MessageBoxW(window,english?L"Check the profile and sample rate.":L"참조 프로필과 샘플레이트를 확인하세요.",L"Nectra Prism",MB_ICONWARNING);return;}
        set(Lag,double(f.delay)/4800);set(GainL,(f.left+1.)*.5);set(GainR,(f.right+1.)*.5);set(BleedAmount,f.amount);
    }
    // Stop painting a stationary display. The host may still automate controls while stopped.
    std::array<double,num> shown{};
    std::array<double,9> shownState{};
    void tick(){
        // Timer ticks alone do not invalidate the meter bitmap. Redraw when
        // audio arrives or when decay has visibly changed the idle meters.
        const auto before=graph.last;
        const auto previousIdle=graph.idle;
        graph.update(p.monitor,p.rate.load());
        const bool changed=before!=graph.last||(graph.idle>previousIdle&&graph.idle>=3&&graph.last!=0);
        metersDirty|=changed;
        bool dirty=p.handler&&p.profileEdited.load();
        if(preview.until&&!preview.active(GetTickCount64())){preview.clear();dirty=true;}
        std::array<double,9> current={p.rate.load(),double(p.route().bits),double(p.capture.phase.load()),
            double(p.capture.percent.load()),double(p.linked.load()),double(p.status.load()),p.progress.load(),double(p.command.load()),double(p.autoProfile.load())};
        if(current!=shownState){shownState=current;dirty=true;}
        for(int j=0;j<num;j++){
            double v=p.param[j].load();
            if(shown[j]!=v){shown[j]=v;dirty=true;}
        }
        if(dirty)invalidateAll();
        else if(metersDirty&&!preview.until){
            RECT meters{0,MulDiv(120,height,H),width,MulDiv(330,height,H)};
            InvalidateRect(window,&meters,FALSE);
        }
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
            case WM_TIMER:if(a==1)self->tick();return 0;
            case WM_PAINT:self->paint();return 0;

            case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:{
                int x=MulDiv(GET_X_LPARAM(b),W,self->width),y=MulDiv(GET_Y_LPARAM(b),H,self->height);
                self->preview.clear();
                int action=self->press(x,y,msg==WM_LBUTTONDBLCLK,(a&MK_SHIFT)!=0);
                if(self->dragging>=0)SetCapture(w);
                if(action==Load||action==Save)self->filePreset(action==Save);
                if(action==LoadRef)self->loadRef();
                self->invalidateAll();return 0;
            }
            case WM_MOUSEMOVE:{
                int x=MulDiv(GET_X_LPARAM(b),W,self->width),y=MulDiv(GET_Y_LPARAM(b),H,self->height);
                int hot=self->hit(x,y).id;
                if(self->hover!=hot){self->hover=hot;self->invalidateAll();}
                if(self->dragging>=0){self->move(x);self->invalidateAll();}
                TRACKMOUSEEVENT tr{sizeof(tr),TME_LEAVE,w,0};TrackMouseEvent(&tr);
                return 0;
            }
            case WM_MOUSELEAVE:self->hover=0;self->invalidateAll();return 0;
            case WM_CAPTURECHANGED:case WM_LBUTTONUP:case WM_CANCELMODE:
                self->endDrag();if(GetCapture()==w)ReleaseCapture();return 0;
            case WM_NCDESTROY:self->canvas.release();self->preview.clear();self->endDrag();self->p.monitor.visible=false;self->window=nullptr;SetWindowLongPtrW(w,GWLP_USERDATA,0);break;
        }
        return CallWindowProcW(self->original,w,msg,a,b);
    }
    void paint(){
        PAINTSTRUCT ps{};auto target=BeginPaint(window,&ps);
        if(!target){EndPaint(window,&ps);return;}
        if(preview.active(GetTickCount64())&&canvas.stretch(target,width,height)){
            EndPaint(window,&ps);return;
        }
        preview.clear();
        bool buffered=canvas.prepare(target,width,height);
        // Exposure of a clean window can reuse its last pixels, including
        // the first refresh after attachment and repeated host paints.
        if(buffered&&canvas.valid&&!fullPaint&&!metersDirty){
            BitBlt(target,0,0,width,height,canvas.dc,0,0,SRCCOPY);
            EndPaint(window,&ps);return;
        }
        HDC dc=buffered?canvas.dc:target;
        int state=SaveDC(dc);
        if(state){
            SetBkMode(dc,TRANSPARENT);SetMapMode(dc,MM_ANISOTROPIC);
            SetWindowExtEx(dc,W,H,nullptr);SetViewportExtEx(dc,width,height,nullptr);
            if(buffered){
                draw(canvas,canvas.valid&&!fullPaint);
                canvas.valid=true;fullPaint=false;metersDirty=false;
            }else{
                PluginCanvas direct;direct.dc=dc;draw(direct);direct.dc=nullptr;
                fullPaint=true;
            }
            RestoreDC(dc,state);
            if(buffered)BitBlt(target,0,0,width,height,dc,0,0,SRCCOPY);
        }
        EndPaint(window,&ps);
    }
};
IPlugView* Processor::createView(FIDString type){
    if(!type||std::strcmp(type,ViewType::kEditor))return nullptr;
    return new(std::nothrow) View(*this);
}
