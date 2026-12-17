#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include "Recovery.h"
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <thread>
using namespace deskapp;
namespace {
constexpr wchar_t appTitle[]=L"Nectra Prism   /   Audio Editor 1.0.0 RC1";
Studio ui;
HWND window;
struct Canvas{
    HDC dc;
    HFONT fonts[2][32]{};
    explicit Canvas(HDC h):dc(h){SetBkMode(h,TRANSPARENT);}
    ~Canvas(){for(auto& row:fonts)for(auto h:row)if(h)DeleteObject(h);}
    COLORREF color(unsigned c){return RGB(c>>16,(c>>8)&255,c&255);}
    void label(int x,int y,int w,int h,Str s,int sz,unsigned rgb,int bold,int align){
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
        auto pen=CreatePen(PS_SOLID,w,color(rgb));auto old=SelectObject(dc,pen);
        MoveToEx(dc,x,y,nullptr);LineTo(dc,x2,y2);SelectObject(dc,old);DeleteObject(pen);
    }
    void image(int x,int y,int w,int h,const std::vector<unsigned>& pixels){
        BITMAPINFO b{};auto& info=b.bmiHeader;info.biSize=sizeof info;info.biWidth=w;
        info.biHeight=-h;info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;
        StretchDIBits(dc,x,y,w,h,0,0,w,h,pixels.data(),&b,DIB_RGB_COLORS,SRCCOPY);
    }
};
struct Handle{
    HANDLE h;~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
};
Bytes loadBytes(const Str& path,bool qtp){
    Handle f{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
    LARGE_INTEGER size{};
    require(f.h!=INVALID_HANDLE_VALUE&&GetFileSizeEx(f.h,&size),L"파일을 열지 못했습니다.");
    require(size.QuadPart>0&&size.QuadPart<=(qtp?240:static_cast<long long>(byteLimit)),L"빈 파일이거나 파일 크기 제한을 초과했습니다.");
    Bytes bytes(static_cast<size_t>(size.QuadPart));DWORD got=0;
    require(ReadFile(f.h,bytes.data(),DWORD(bytes.size()),&got,nullptr)&&got==bytes.size(),L"파일을 모두 읽지 못했습니다.");return bytes;
}
void writeNew(const Str& path,const void* data,size_t n){
    bool ok=false;
    {
        Handle file{CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr)};
        require(file.h!=INVALID_HANDLE_VALUE,L"새 파일을 만들 수 없습니다. 기존 파일과 다른 이름이나 쓰기 가능한 폴더를 선택하세요.");
        DWORD done=0;ok=WriteFile(file.h,data,DWORD(n),&done,nullptr)&&done==n&&FlushFileBuffers(file.h);
    }
    if(!ok){DeleteFileW(path.c_str());throw Str(L"저장에 실패했습니다. 디스크 공간을 확인하세요.");}
}
Str dialog(bool save,bool settings){
    wchar_t path[4096]{};
    if(save){
        auto file=ui.title.substr(0,ui.title.find_last_of(L'.'))+(settings?L"-Prism.qtp":L"-Prism.wav");
        std::wcsncpy(path,file.c_str(),4095);
    }
    OPENFILENAMEW o{};o.lStructSize=sizeof o;o.hwndOwner=window;o.lpstrFile=path;o.nMaxFile=4096;
    o.lpstrFilter=settings?L"Prism (*.qtp)\0*.qtp\0\0":L"Wave (*.wav)\0*.wav\0\0";
    o.lpstrDefExt=settings?L"qtp":L"wav";
    o.lpstrTitle=save?L"새 이름으로 저장   ·   기존 파일은 보호됩니다":L"열기";
    o.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY|(save?0:OFN_FILEMUSTEXIST);
    return (save?GetSaveFileNameW(&o):GetOpenFileNameW(&o))?Str(path):Str{};
}
Audio example(int j){
    auto res=FindResourceW(nullptr,MAKEINTRESOURCEW(100+j),RT_RCDATA);
    require(res!=nullptr,L"내장 예제를 찾지 못했습니다.");
    auto ptr=static_cast<const unsigned char*>(LockResource(LoadResource(nullptr,res)));
    require(ptr!=nullptr,L"예제를 읽지 못했습니다.");return decode(ptr,SizeofResource(nullptr,res));
}
#include "Session.h"
bool discard(){return session.discard();}
void showExample(int n){
    ui.opened(example(n),n==1?L"한국어 음성  ·  키보드와 마우스.wav":L"간섭음 예제.wav",n);session.newSource();
}
void openPath(const Str& path){
    if(path.empty())return;
    if(!_wcsicmp(project::Path(path).extension().c_str(),L".prism")){session.open(path);return;}
    auto bytes=loadBytes(path,false);
    auto a=decode(bytes.data(),bytes.size());
    if(discard()){ui.opened(a,path.substr(path.find_last_of(L"/\\")+1),0);session.newSource();}
}
struct Player{
    HWAVEOUT h=nullptr;WAVEHDR hdr{};std::vector<int16_t> samples;int first=0,endFrame=0;bool preview=false;
    void close(){
        if(h){waveOutReset(h);if(hdr.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(h,&hdr,sizeof hdr);
            waveOutClose(h);h=nullptr;}
        hdr={};ui.playing=false;ui.auditioning=preview=false;samples.clear();
    }
    void play(int start){
        close();auto& d=ui.d;
        if(start<d.selection.a||start>=d.selection.b)start=d.selection.a;
        samples=monitorAudio(d,ui.listen,{start,d.selection.b});
        submit(start,d.selection.b,false);
    }
    void audition(Audio audio,Span s){
        close();Document v;v.open(audio);
        int l=std::max(0,s.a-audio->rate/4),h=std::min({audio->n(),s.b+audio->rate/4,l+audio->rate*10});
        samples=monitorAudio(v,1,{l,h});submit(l,h,true);
    }
    void submit(int start,int last,bool temporary){
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        require(waveOutOpen(&h,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)==MMSYSERR_NOERROR,L"기본 출력 장치를 열 수 없습니다. Windows 소리 설정 또는 독점 모드를 확인하세요.");
        hdr.lpData=reinterpret_cast<LPSTR>(samples.data());hdr.dwBufferLength=DWORD(samples.size()*2);
        if(waveOutPrepareHeader(h,&hdr,sizeof hdr)!=MMSYSERR_NOERROR||waveOutWrite(h,&hdr,sizeof hdr)!=MMSYSERR_NOERROR){
            close();throw Str(L"오디오 재생에 실패했습니다.");
        }
        ui.playing=true;first=ui.d.cursor=start;ui.auditioning=preview=temporary;endFrame=last;
    }
    void tick(){
        if(!h)return;
        auto& d=ui.d;
        if(hdr.dwFlags&WHDR_DONE){close();d.cursor=d.selection.a;return;}
        MMTIME t{};t.wType=TIME_SAMPLES;
        if(waveOutGetPosition(h,&t,sizeof t))return;
        double sec=t.wType==TIME_SAMPLES?t.u.sample/48000.:t.wType==TIME_BYTES?t.u.cb/192000.:t.wType==TIME_MS?t.u.ms*.001:0;
        d.cursor=std::min(endFrame,first+int(sec*d.current->rate));
    }
} player;
void repaint(){InvalidateRect(window,nullptr,FALSE);}
struct TaskResult{Audio audio;ScanReport report;Str message,label;Span changed;int op=0;};
Work work;
TaskResult result;
std::thread worker;
std::atomic<bool> finished{false};
void startWork(int op){
    auto& d=ui.d;
    auto source=d.current,room=d.room;Span selection=d.selection;
    auto plan=ui.plan;auto low=d.low,high=d.high;int reduction=ui.atten;
    work.cancel=false;work.pct=0;finished=false;result={};result.op=op;
    Region region;
    if(op==DoEdit||op==TryEdit){region=ui.request();selection=region.span;result.label=toolLabel(region.tool);}
    else result.label=(op==Render||op==TryAuto)?L"자동 복원":L"대역 감쇠";
    result.changed=selection;
    worker=std::thread([=]{
        try{
            if(op==Analyze){
                result.report=scan(*source,selection,work);
                result.audio=roomEstimate(*source,selection,result.report);
            }else if(op==Render||op==TryAuto)result.audio=process(*source,selection,plan,room,work);
            else if(op==DoEdit||op==TryEdit)result.audio=precisionEdit(*source,region,work);
            else result.audio=attenuate(*source,selection,low,high,reduction,work);
        }catch(const Str& err){result.message=err;}
        catch(...){result.message=L"처리할 메모리가 부족합니다. 더 짧은 파일로 시도하세요.";}
        finished=true;
    });
    ui.busy=true;
}
void complete(){
    worker.join();ui.busy=false;auto res=std::move(result);
    if(work.cancel){ui.status=L"취소했습니다. 음원은 바뀌지 않았습니다.";return;}
    if(!res.message.empty())throw res.message;
    if(res.op==TryEdit||res.op==TryAuto){
        player.audition(res.audio,res.changed);
        ui.status=L"미리 듣기  ·  최대 10초   /   편집본과 기록은 그대로입니다.";
    }else if(res.op==Analyze){ui.analyzeDone(res.report,res.audio);session.changed();}
    else{
        int from=ui.d.cursor;
        bool brush=res.op==DoEdit&&ui.region.brush();
        if(brush){ui.d.selection=res.changed;ui.d.band=false;from=res.changed.a;}
        ui.d.commit(res.audio,res.label);ui.follow();ui.listen=1;ui.refresh();ui.analyzed=false;
        if(brush)ui.region.clear();
        ui.d.cursor=from;session.changed();
        ui.status=L"편집을 적용했습니다. A는 처음 연 원본, B는 편집본입니다. 차이 듣기로 제거된 소리를 확인하세요.";
    }
}
int checkEditor();
void act(int id){
    auto& d=ui.d;
    if(ui.busy){if(id==Abort)work.cancel=true;return;}
    if(id==DemoMenu||id==ToolsMenu){
        HMENU menu=CreatePopupMenu();if(!menu)return;
        bool demo=id==DemoMenu;
        AppendMenuW(menu,MF_STRING,demo?DeskDemo:HelpDesk,demo?L"타건음 예제":L"사용법과 단축키");
        AppendMenuW(menu,MF_STRING,demo?ToneDemo:SelfCheck,demo?L"간섭음 예제":L"자체 검사");
        RECT rc{};GetClientRect(window,&rc);
        POINT point{MulDiv(demo?264:367,rc.right,W),MulDiv(56,rc.bottom,V)};ClientToScreen(window,&point);
        int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,window,nullptr);
        DestroyMenu(menu);if(choice)act(choice);return;
    }
    if(id==Play){player.play(ui.playing?d.selection.a:d.cursor);return;}
    if(id>=Orig&&id<=Diff){
        bool on=ui.playing;player.tick();if(player.preview)player.close();ui.listen=id-Orig;
        if(on)player.play(d.cursor);
        return;
    }
    player.close();
    if(id==ProjectSave||id==ProjectCopy){session.saveAs(id==ProjectCopy);return;}
    if(id==ProjectOpen){session.open(session.ask(false));return;}
    if(id==Autosave){session.toggle();return;}
    if(id>=HistoryId&&id<=HistoryId+int(d.history.size())){
        if(size_t(id-HistoryId)!=d.index)session.changed();
        d.jump(size_t(id-HistoryId));ui.refresh();ui.analyzed=false;ui.listen=1;
        ui.status=L"편집 기록의 선택한 단계로 이동했습니다. 새로 적용하면 이후 기록이 사라집니다.";return;
    }
    if(id>=ToolId&&id<ToolId+4){ui.choose(Tool(id-ToolId));session.changed();return;}
    if(id>=Task&&id<Task+4){ui.changeTask(id-Task,ui.power);session.changed();return;}
    if(id>=Strength&&id<Strength+3){
        session.changed();ui.power=id-Strength;if(ui.analyzed)ui.update();else ui.status=L"강도를 선택했습니다. ‘분석 및 추천’을 누르면 새 강도가 반영됩니다.";return;
    }
    switch(id){
        case Format:case UndoEdit:case RedoEdit:case ClearRoom:case Defaults:case Quality:
        case Depth:case Margin:case Blend:case Radius:case EraseStroke:case EraseAll:session.changed();break;
        default:break;
    }
    switch(id){
        case Stop:d.cursor=d.selection.a;break;
        case ShowAssist:ui.precise=false;ui.status=L"자동 복원은 선택한 시간의 전체 대역을 처리합니다.";break;
        case ShowPrecise:ui.choose(ui.region.tool);ui.follow();break;
        case Earlier:ui.page=std::max(0,ui.page-6);break;
        case Later:if(ui.page+6<=int(d.history.size()))ui.page+=6;break;
        case TryAuto:case TryEdit:case DoEdit:startWork(id);break;
        case Margin:ui.region.margin=(ui.region.margin+3)%15;break;
        case Blend:ui.region.blend=ui.region.blend<=25?100:ui.region.blend-25;break;
        case Radius:{int& r=ui.region.radius;r=r==60?120:r==120?240:r==240?480:r==480?960:60;break;}
        case EraseStroke:ui.region.removeLast();ui.status=L"마지막 브러시 획을 지웠습니다.";break;
        case EraseAll:ui.region.clear();ui.status=L"적용 전 브러시 획을 지웠습니다.";break;
        case SelfCheck:checkEditor();break;
        case HelpDesk:
            MessageBoxW(window,
                L"예제 → 타건음 예제  ·  미리 듣기 → 복원 적용 → 재생 → A와 B로 비교합니다.\n"
                L"간섭음 예제  ·  정밀 편집에서 미리 듣기 → 적용으로 확인합니다.\n\n"
                L"정밀 편집  ·  드래그로 영역을 정하거나 브러시로 소리를 그립니다. 우클릭은 마지막 획을 지웁니다.\n"
                L"편집 기록  ·  원하는 단계로 이동합니다. 새로운 편집을 적용할 때 이후 단계가 사라집니다.\n"
                L"파일을 열고 용도를 고른 뒤 분석 및 추천을 누르세요.\n"
                L"배경 소음 기준이 없으면 잡음만 있는 0.3~10초를 드래그한 뒤 잡음 학습을 누릅니다.\n"
                L"파형은 시간 선택, 스펙트럼은 시간과 주파수를 함께 선택합니다.\n"
                L"복원 적용은 모든 대역을 처리합니다. 원하는 대역만 줄일 때는 선택 대역 감쇠를 사용하세요.\n\n"
                L"Space 재생·정지    A 원본    B 편집본    D 차이    Esc 취소·정지\n"
                L"Ctrl+O WAV 열기    Ctrl+S WAV 내보내기    Ctrl+A 전체 선택    Ctrl+Z / Y 취소·다시 실행\n"
                L"Ctrl+Shift+O 프로젝트 열기    Ctrl+Shift+S 프로젝트 저장\n"
                L"프로젝트에는 원본, 편집본, 잡음 기준, 설정, 편집 기록과 미적용 브러시 획도 들어 있습니다.\n\n"
                L"재생은 Windows 기본 출력, 저장은 현재 편집본 전체와 입력 샘플레이트를 사용합니다.",
                appTitle,MB_OK);break;
        case LoadWav:openPath(dialog(false,false));break;
        case DeskDemo:case ToneDemo:if(discard())showExample(id==DeskDemo?1:2);break;
        case Format:ui.fp=!ui.fp;ui.status=ui.fp?L"32비트 부동소수점 WAV로 저장합니다.":L"24비트 정수 WAV로 저장합니다.";break;
        case SaveWav:{
            if(!ui.fp){
                bool over=false;
                for(int c=0;c<d.current->nc;c++)for(float v:d.current->x[c])if(std::abs(v)>1){over=true;break;}
                if(over&&MessageBoxW(window,L"0 dBFS 초과 샘플이 잘립니다. 계속하시겠습니까? 취소 후 32f로 바꾸면 보존됩니다.",appTitle,MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)break;
            }
            auto path=dialog(true,false);if(path.empty())break;
            auto data=encode(*d.current,ui.fp);writeNew(path,data.data(),data.size());
            ui.status=L"WAV를 내보냈습니다. 편집 기록은 프로젝트에 별도로 저장하세요.";break;
        }
        case Export:{
            if(!ui.plan.count)break;
            auto path=dialog(true,true);if(path.empty())break;
            auto q=preset(ui.plan);writeNew(path,&q,sizeof q);ui.status=L"설정을 저장했습니다. 잡음 기준은 별도입니다.   "+path;break;
        }
        case Import:{
            auto path=dialog(false,true);if(path.empty())break;
            ui.plan=importPreset(loadBytes(path,true));session.changed();ui.proposed=false;ui.analyzed=false;
            ui.status=L"설정을 불러왔습니다. 음원은 그대로입니다. 직렬 체인에서 제외된 항목은 — 로 표시됩니다.";break;
        }
        case UndoEdit:case RedoEdit:
            if(id==UndoEdit)d.back();else d.forward();ui.refresh();ui.analyzed=false;ui.listen=1;
            ui.follow();ui.status=id==UndoEdit?L"마지막 편집을 취소했습니다.":L"마지막 편집을 다시 적용했습니다.";break;
        case ViewSel:d.view=d.selection;ui.refresh();break;
        case ViewAll:d.view=d.current->full();ui.refresh();break;
        case SelectAll:if(d.selection.size()!=d.current->n())ui.analyzed=false;d.all();d.view=d.selection;ui.refresh();break;
        case ClearRoom:d.room.reset();d.manual=false;ui.status=L"잡음 기준을 지웠습니다.";break;
        case LearnRoom:d.learn();session.changed();ui.analyzed=false;ui.refresh();ui.status=L"잡음 기준을 지정하고 전체 파일을 선택했습니다.";break;
        case Defaults:ui.analyzed=false;ui.presetDefaults();break;
        case Analyze:case Render:case Notch:startWork(id);break;
        case Quality:ui.plan.k[Mode]=float((int(std::round(ui.plan.k[Mode]*3))+1)%4)/3;ui.proposed=false;break;
        case Depth:ui.atten=ui.atten==6?12:ui.atten==12?24:ui.atten==24?48:6;break;
    }
}
int keyAction(WPARAM key){
    bool ctrl=GetKeyState(VK_CONTROL)<0;
    if(key==VK_ESCAPE)return ui.busy?Abort:Stop;
    if(ctrl){
        switch(key){
            case 'O':return GetKeyState(VK_SHIFT)<0?ProjectOpen:LoadWav;
            case 'S':return GetKeyState(VK_SHIFT)<0?ProjectSave:SaveWav;
            case 'A':return SelectAll;
            case 'Z':return ui.d.canUndo()?UndoEdit:No;
            case 'Y':return ui.d.canRedo()?RedoEdit:No;
        }
    }else switch(key){
        case VK_SPACE:return ui.playing?Stop:Play;
        case 'A':return Orig;
        case 'B':return Edited;
        case 'D':return Diff;
    }
    return No;
}
LRESULT CALLBACK events(HWND h,UINT m,WPARAM w,LPARAM l)try{
    RECT size{};GetClientRect(h,&size);
    auto x=MulDiv(GET_X_LPARAM(l),W,std::max(1L,size.right)),y=MulDiv(GET_Y_LPARAM(l),V,std::max(1L,size.bottom));
    switch(m){
        case WM_CREATE:window=h;DragAcceptFiles(h,TRUE);SetTimer(h,1,40,nullptr);return 0;
        case WM_ERASEBKGND:return 1;
        case WM_GETMINMAXINFO:{
            auto info=reinterpret_cast<MINMAXINFO*>(l);info->ptMinTrackSize={900,600};return 0;
        }
        case WM_PAINT:{
            PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);auto mem=CreateCompatibleDC(dc);
            auto bmp=CreateCompatibleBitmap(dc,size.right,size.bottom);
            if(!bmp||!mem||size.right<1||size.bottom<1){
                if(bmp)DeleteObject(bmp);if(mem)DeleteDC(mem);EndPaint(h,&ps);return 0;
            }
            auto old=SelectObject(mem,bmp);auto state=SaveDC(mem);
            SetMapMode(mem,MM_ANISOTROPIC);SetWindowExtEx(mem,W,V,nullptr);SetViewportExtEx(mem,size.right,size.bottom,nullptr);
            SetStretchBltMode(mem,HALFTONE);SetBrushOrgEx(mem,0,0,nullptr);
            {Canvas c(mem);ui.paint(c,work.pct.load());}
            RestoreDC(mem,state);BitBlt(dc,0,0,size.right,size.bottom,mem,0,0,SRCCOPY);
            SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);EndPaint(h,&ps);return 0;
        }
        case WM_TIMER:
            session.tick();
            if(ui.busy){if(finished.load())complete();repaint();}
            else if(ui.playing){player.tick();repaint();}
            return 0;
        case WM_DROPFILES:{
            wchar_t p[4096]{};auto drop=reinterpret_cast<HDROP>(w);UINT n=DragQueryFileW(drop,0,p,4096);DragFinish(drop);
            if(n&&!ui.busy){player.close();openPath(p);repaint();}return 0;
        }
        case WM_LBUTTONDOWN:{
            auto id=ui.which(x,y);
            if(!ui.busy&&x>=X&&x<X+pw&&((y>=189&&y<=291)||(y>=Y&&y<Y+ph))){
                player.close();ui.beginSelect(x,y);SetCapture(h);
            }else if(!ui.busy&&id>=Slider&&id<Slider+6){
                player.close();ui.drag=id;SetCapture(h);ui.move(x,y,false);
            }else if(id)act(id);
            repaint();return 0;
        }
        case WM_RBUTTONDOWN:if(!ui.busy&&!ui.drag&&ui.painting()&&!ui.region.ink.empty()){act(EraseStroke);repaint();}return 0;
        case WM_MOUSELEAVE:ui.hover=0;repaint();return 0;
        case WM_MOUSEMOVE:
            if(ui.hover!=ui.which(x,y)){
                ui.hover=ui.which(x,y);TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);repaint();
            }
            if(ui.drag){ui.move(x,y,false);repaint();}
            if(ui.which(x,y))SetCursor(LoadCursorW(nullptr,IDC_HAND));
            else if(!ui.busy&&x>=X&&x<X+pw&&y>=189&&y<Y+ph)SetCursor(LoadCursorW(nullptr,IDC_CROSS));
            else SetCursor(LoadCursorW(nullptr,IDC_ARROW));
            return 0;
        case WM_LBUTTONUP:if(ui.drag){int kind=ui.drag;ui.move(x,y,true);if(kind>=3||session.pending()||!session.target.empty())session.changed();ReleaseCapture();repaint();}return 0;
        case WM_CAPTURECHANGED:if(ui.drag>=3)session.changed();ui.drag=0;return 0;
        case WM_KEYDOWN:if(!(l&(1L<<30))&&!ui.drag){int id=keyAction(w);if(id){act(id);repaint();}}return 0;
        case WM_CLOSE:
            if(ui.busy){work.cancel=true;return 0;}
            player.close();if(discard()){session.clean();DestroyWindow(h);}return 0;
        case WM_DESTROY:
            KillTimer(h,1);player.close();work.cancel=true;if(worker.joinable())worker.join();PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}catch(const Str& err){ui.status=err;repaint();MessageBoxW(h,err.c_str(),appTitle,MB_ICONWARNING);return 0;}
catch(...){MessageBoxW(h,L"작업을 완료할 수 없습니다. 메모리와 장치를 확인하세요.",appTitle,MB_ICONERROR);return 0;}
int checkEditor(){
    auto a=example(1),b=example(2);Work job;
    auto report=scan(*a,a->full(),job);auto plan=Proposal::make(report,0,1);
    require(plan.desk&&plan.noise&&plan.latency()==127,L"분석 점검 실패");
    auto out=process(*a,a->full(),plan,cut(*a,{0,96000}),job);
    require(out->n()==a->n()&&out->x[0]!=a->x[0],L"복원 점검 실패");
    auto wav=encode(*out,true);require(decode(wav.data(),wav.size())->x[0]==out->x[0],L"WAV 점검 실패");
    auto fixed=attenuate(*b,{86880,103200},3020,3570,24,job);require(fixed->x[0]!=b->x[0],L"대역 감쇠 점검 실패");
    Document d;d.open(b);d.selection={86880,103200};
    Region reg;reg.span=d.selection;reg.low=3020;reg.high=3570;
    d.commit(precisionEdit(*b,reg,job),L"Smart");
    require(d.current->x[0]!=b->x[0],L"정밀 복원 실패");
    reg.tool=Tool::Brush;reg.ink={{240,{{86880,3280},{103200,3280}}}};
    d.selection=reg.span=reg.inkBounds(*b);d.commit(precisionEdit(*d.current,reg,job),L"Brush");
    auto expected=d.current->x[0];d.jump(0);require(d.current->x[0]==b->x[0],L"되돌리기 실패");
    d.jump(2);require(d.current->x[0]==expected,L"다시 실행 실패");
    Studio test;test.opened(a,L"프로젝트 검사.wav",1);
    test.d.commit(out,L"복원");test.d.back();
    wchar_t temp[MAX_PATH+1]{};auto len=GetTempPathW(MAX_PATH,temp);
    require(len>0&&len<MAX_PATH,L"임시 경로 오류");
    auto dir=project::Path(temp)/(L"PrismCheck-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    require(project::fs::create_directory(dir),L"자체 검사 폴더 오류");
    auto examplePath=dir/L"복원 검사.prism";
    try{
        project::save(examplePath,test);auto roundtrip=project::load(examplePath);
        auto& doc=roundtrip.ui.d;require(doc.canRedo()&&doc.manual&&doc.room&&doc.room->x[0]==test.d.room->x[0],L"프로젝트 기록 검사 실패");
        doc.forward();require(doc.current->x[0]==out->x[0],L"프로젝트 다시 실행 실패");
        project::save(project::slot(dir,1),test,1);bool fallback=false;
        require(project::latest(dir,fallback).generation==1,L"복구본 검사 실패");
    }catch(...){std::error_code ec;project::fs::remove_all(dir,ec);throw;}
    {std::error_code ec;project::fs::remove_all(dir,ec);}
    MessageBoxW(window,L"PASS   ·   예제, 복원, 브러시, WAV 변환, 프로젝트 저장·열기, 편집 기록 및 복구본 검사 성공\n오디오 장치와 화면 조작은 별도 점검이 필요합니다.",appTitle,MB_OK);
    return 0;
}
} // namespace
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show)try{
    SetProcessDPIAware();
    int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    Str path=argv&&argc>1?argv[1]:L"";if(argv)LocalFree(argv);
    if(path==L"--self-test")return checkEditor();
    showExample(1);
    WNDCLASSEXW c{};c.cbSize=sizeof c;c.hInstance=instance;c.lpfnWndProc=events;c.lpszClassName=L"Nectra.Prism.Desktop.0210";
    c.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));c.hIconSm=c.hIcon;c.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    require(RegisterClassExW(&c)!=0,L"편집기 창을 초기화하지 못했습니다.");
    RECT area{};SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    double scale=std::clamp(std::min((area.right-area.left-36.)/W,(area.bottom-area.top-66.)/V),.72,1.35);
    RECT frame{0,0,LONG(W*scale),LONG(V*scale)};AdjustWindowRect(&frame,WS_OVERLAPPEDWINDOW,FALSE);
    int width=frame.right-frame.left,height=frame.bottom-frame.top;
    auto h=CreateWindowExW(0,c.lpszClassName,appTitle,WS_OVERLAPPEDWINDOW,(area.left+area.right-width)/2,
        (area.top+area.bottom-height)/2,width,height,nullptr,nullptr,instance,nullptr);
    require(h!=nullptr,L"편집기 창을 열지 못했습니다.");
    ShowWindow(h,show);UpdateWindow(h);
    session.init();
    if(session.held&&path.empty())try{session.recover();repaint();}catch(const Str& e){MessageBoxW(h,e.c_str(),appTitle,MB_ICONWARNING);}
    if(!path.empty())try{openPath(path);repaint();}catch(const Str& e){MessageBoxW(h,e.c_str(),appTitle,MB_ICONWARNING);}
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    return 0;
}catch(const Str& err){MessageBoxW(nullptr,err.c_str(),appTitle,MB_ICONERROR);return 1;}
catch(...){MessageBoxW(nullptr,L"초기화 실패",appTitle,MB_ICONERROR);return 1;}
