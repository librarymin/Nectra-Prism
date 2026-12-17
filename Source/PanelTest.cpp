#define main runPluginTests
#include "Checks.cpp"
#undef main
#include "Panel.h"
#include <locale>
#include <codecvt>
#include <cassert>
struct Dump{
    void curves(const int (&y)[2][Spectrum::columns],unsigned iris,unsigned mint){
        auto at=[](int i){return 70+572*i/(Spectrum::columns-1);};
        for(int i=1;i<Spectrum::columns;i++)
            if(y[1][i]<251)box(at(i-1),y[1][i],at(i)-at(i-1),252-y[1][i],0x1b353d);
        for(int c=0;c<2;c++)for(int i=1;i<Spectrum::columns;i++)
            stroke(at(i-1),y[c][i-1],at(i),y[c][i],c?mint:iris,c?2:1);
    }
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
    void label(int x,int y,int w,int h,std::wstring s,int size,unsigned rgb,int weight,int align){
        std::wstring_convert<std::codecvt_utf8<wchar_t>> conv;
        std::cout<<"t "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<size<<" "<<rgb<<" "<<weight<<" "<<align<<" "<<conv.to_bytes(s)<<"\n";
    }
};

struct Validate{
    int labels=0;
    void curves(const int (&y)[2][Spectrum::columns],unsigned,unsigned){
        for(auto& row:y)for(int v:row)check(v>=162&&v<=252);
    }
    void box(int x,int y,int w,int h,unsigned,int=0){check(x>=0&&y>=0&&x+w<=920&&y+h<=694);}
    void stroke(int,int,int,int,unsigned,int){}
    void label(int x,int y,int w,int h,std::wstring,int,unsigned,int,int){++labels;box(x,y,w,h,0);}
};
int main(int argc,char** argv){
    auto owner=std::make_unique<Processor>();auto& p=*owner;mono(p,48000);
    PrismPanel u(p);Validate g;
    auto draw=[&](){
        u.draw(g);
        for(auto a:u.hits){
            check(a.x>=0&&a.x+a.w<=920&&a.y>=0&&a.y+a.h<=694);
            for(auto b:u.hits)if(a.id!=b.id)check(a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y);
        }
    };
    auto click=[&](int id){
        draw();
        for(auto a:u.hits)if(a.id==id){
            check(u.press(a.x+a.w/2,a.y+a.h/2)==id);u.endDrag();return;
        }
        check(false);
    };
    using U=PrismPanel;
    ResizePreview test;test.resize(10,false);check(!test.active(10));
    test.resize(40,true);check(test.active(159)&&!test.active(160));
    test.resize(150,true);check(test.active(160)&&!test.active(270));test.clear();check(!test.active(155));
    auto partial=[&](){
        auto old=u.hits;g.labels=0;u.draw(g,true);
        check(g.labels>0&&g.labels<=32&&old.size()==u.hits.size());
        for(auto a:old)check(u.hit(a.x+a.w/2,a.y+a.h/2).id==a.id);
    };
    check(U::constrain(170,100,920,694).first==736&&U::constrain(2000,1700,920,694).first==1840);
    bool found[32]{};
    for(int k=0;k<2;k++){
        for(int j=0;j<7;j++){click(U::Tab+j);check(u.page==j);draw();partial();
            for(auto h:u.hits)if(h.id>=U::Param)found[h.id-U::Param]=true;}
        click(U::Language);check(u.english==(k==0));
    }
    for(int n=2;n<32;n++)check(found[n]||n==Mode);
    for(int k=0;k<4;k++){click(U::Task+k);check(u.matches(k));click(U::Quality+k);check(p.mode()==k);}
    click(U::Direct);check(p.param[Bypass]==1&&p.param[Listen]==0);
    click(U::Removed);check(p.param[Bypass]==0&&p.param[Listen]==1);
    click(U::Processed);check(p.param[Bypass]==0&&p.param[Listen]==0);
    click(U::Task);click(U::Param+Keyboard);check(p.param[Keyboard]==.5);
    draw();u.press(100,446,false,true);u.move(162);u.endDrag();check(p.param[Keyboard]>.53&&p.param[Keyboard]<.54);
    u.press(122,448,true);check(u.matches(0));
    click(U::Tab+4);click(U::Plus);check(p.param[Lag]>0);click(U::Minus);check(p.param[Lag]==0);
    click(U::Tab+5);click(U::Empty);click(U::Add+2);click(U::Add+3);click(U::Slot+2);
    check(p.route().id(0)==3);click(U::Slot);check(p.route().off(0));click(U::Slot+3);check(p.route().size()==1);
    click(U::Serial);check(p.route().size()==5);click(U::Integrated);check(!p.route().bits);
    click(U::Task);click(U::Tab+6);click(U::Scan);
    std::ifstream f(argv[1],std::ios::binary);check(f);f.seekg(44);V x;short s;
    while(f.read((char*)&s,2))x.push_back(s/32768.f);
    p.monitor.visible=true;auto out=render(p,x,64);
    check(p.capture.phase==Capture::Done);click(U::Apply);check(u.canRecall);click(U::Recall);check(u.matches(0));
    auto peak=std::max_element(x.begin(),x.end(),[](float a,float b){return std::abs(a)<std::abs(b);})-x.begin();
    for(int i=peak-9000;i<peak+900;i++){
        check(i>=0&&i+127<int(out.size()));p.monitor.push(x[i],out[i+127]);
        if(i%1500==0||i==peak+899){p.monitor.head=p.monitor.write;u.graph.update(p.monitor,48000);}
    }
    check(u.graph.peak[0]>-60&&u.graph.peak[1]>-60);
    u.page=argc>2?std::atoi(argv[2]):3;u.english=argc>3;
    if(u.page==5)click(U::Serial);
    draw();Dump print;u.draw(print);
    for(int i=0;i<60;i++)u.graph.update(p.monitor,48000);check(u.graph.peak[0]==-96);
    std::cerr<<"PASS 32 parameters, resize settling, meter-only hit map, 7 tabs x 2 languages, bounds, gestures, sizing, presets, audition, routing, scan/undo, meter decay"<<std::endl;
}
