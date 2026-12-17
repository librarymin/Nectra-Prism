#include "Project.h"
#include <iostream>
#include <fstream>
#include <locale>
#include <codecvt>
#include <cassert>
using namespace deskapp;
struct Dump{
    void box(int x,int y,int w,int h,unsigned rgb,int radius=0){
        std::cout<<"b "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<rgb<<" "<<radius<<"\n";
    }
    void stroke(int x,int y,int x1,int y1,unsigned rgb,int weight){
        std::cout<<"l "<<x<<" "<<y<<" "<<x1<<" "<<y1<<" "<<rgb<<" "<<weight<<"\n";
    }
    void image(int x,int y,int w,int h,const std::vector<unsigned>& pixels){
        assert(int(pixels.size())==w*h);
        std::cout<<"i "<<x<<" "<<y<<" "<<w<<" "<<h<<"\n";
        std::ofstream f("overview.bin",std::ios::binary);f.write((const char*)pixels.data(),w*h*4);
    }
    void label(int x,int y,int w,int h,Str s,int size,unsigned rgb,int weight,int align){
        std::wstring_convert<std::codecvt_utf8<wchar_t>> conv;
        std::cout<<"t "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<size<<" "<<rgb<<" "<<weight<<" "<<align<<" "<<conv.to_bytes(s)<<"\n";
    }
};
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1]).find(".prism")!=std::string::npos){
        auto state=project::load(argv[1]);auto& ui=state.ui;Dump g;
        ui.projectName=L"Prism-0.18-Demo.prism";ui.refresh();
        ui.status=L"프로젝트 열기   ·   "+ui.title+L"   /   기록 "+num(ui.d.index)+L" / "+num(ui.d.history.size());
        ui.paint(g,0);
        assert(ui.which(1100,744)==ProjectCopy&&ui.which(900,746)==ProjectOpen);
        assert(ui.which(1020,746)==ProjectSave&&ui.which(761,746)==Autosave);
        assert(ui.which(565,30)==UndoEdit&&ui.which(681,30)==RedoEdit);
        assert(ui.d.index==1&&ui.d.history.size()==2);
        return 0;
    }
    std::ifstream f(argv[1],std::ios::binary);Bytes b(std::istreambuf_iterator<char>(f),{});assert(b.size());
    Studio ui;Dump g;ui.opened(decode(b.data(),b.size()),argc>2?L"간섭음 예제.wav":L"한국어 음성  ·  키보드와 마우스.wav",argc>2?2:1);
    if(argc>3){
        Work job;assert(ui.precise);
        auto& d=ui.d;
        auto preview=precisionEdit(*d.current,ui.request(),job);
        assert(d.history.empty()&&!d.dirty()&&d.original==d.current);
        d.commit(preview,L"돌출음 억제");ui.follow();ui.refresh();
        ui.choose(Tool::Brush);
        auto y=Y+int(std::round(position(3300,d.current->rate)*ph));
        ui.beginSelect(ui.at(86880),y);
        ui.move(ui.at(97300),y-1,false);ui.move(ui.at(103200),y,true);
        assert(ui.region.ink.size()==1&&ui.region.points==3);
        auto r=ui.request();
        auto fixed=precisionEdit(*d.current,r,job);
        assert(fixed->x[0]!=d.current->x[0]&&d.history.size()==1);
        ui.paint(g,0);
        assert(ui.which(960,351)==TryEdit&&ui.which(1120,350)==DoEdit);
        assert(ui.which(979,512)==HistoryId+1);
        d.selection=r.span;d.commit(fixed,L"브러시");ui.region.clear();
        assert(d.history.size()==2);d.jump(0);assert(d.current->x[0]==d.original->x[0]);d.jump(2);
        assert(d.current->x[0]==fixed->x[0]);return 0;
    }
    ui.paint(g,0);if(argc==2)assert(ui.which(1000,590)==TryAuto&&ui.which(1130,590)==Render);
    if(argc>2)assert(ui.which(1090,354)==DoEdit);
    assert(ui.which(1140,27)==SaveWav&&ui.which(300,27)==DemoMenu&&ui.which(418,27)==ToolsMenu);
    ui.beginSelect(X+25,Y+15);ui.move(X+112,Y+78,true);assert(ui.d.band&&ui.d.low<ui.d.high&&ui.d.selection.size()>128);
    ui.beginSelect(X+20,220);ui.move(X+150,220,true);assert(!ui.d.band);
    ui.drag=Slider;ui.move(1156,377,true);assert(ui.plan.k[Keyboard]==1.f);
}
