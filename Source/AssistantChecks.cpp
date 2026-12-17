#define main otherChecks
#include "Checks.cpp"
#undef main
// Read the mono 48k Desk fixture (raw f32le) on stdin.
int main(){
    constexpr int rate=48000;
    auto z=std::make_unique<Processor>();auto& p=*z;
    mono(p,rate);
    V input(5*rate);
    check(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()*sizeof(float)));
    auto dry=render(p,input,64);
    auto& cap=p.capture;
    check(cap.start()&&!cap.start());
    auto tapped=render(p,input,64);
    check(error(tapped,dry)==0&&cap.phase==Capture::Done&&cap.percent==100);
    auto r=cap.snapshot;
    check(r.valid()&&r.samples==5*rate&&r.bursts==4&&r.clicks==2);
    std::cout<<"5 s Desk, 64 frame host. Scan vs normal max difference "<<error(tapped,dry)
        <<". Impacts "<<r.bursts<<", clicks "<<r.clicks<<", low level "<<r.floor<<" dBFS\n";
    auto d=Proposal::make(r,0,1),v=Proposal::make(r,1,1);
    check(d.count&&d.noise&&d.desk&&!d.route.bits&&d.latency()==127);
    check(v.route.valid()&&v.route.has(1)&&v.route.has(2)&&v.route.has(3)&&v.route.has(4));
    check(Proposal::make(r,0,0).k[Keyboard]<d.k[Keyboard]&&Proposal::make(r,0,2).k[Keyboard]>d.k[Keyboard]);
    auto g=Proposal::make(r,2,2);
    for(int i:{Keyboard,Mouse,Focus,Tail,Ess,Pop,NeuralVoice})check(!g.k[i]);
    std::cout<<"Discord latency "<<d.latency()<<", Dialogue "<<v.latency()<<" samples. Guitar guard and strength pass\n";
    float* b=input.data();
    check(cap.start());cap.cancel();check(cap.phase==Capture::Idle);
    check(cap.start());cap.tick(&b,1,64,rate,0);cap.cancel();cap.tick(&b,1,64,rate,0);check(cap.phase==Capture::Idle);
    check(cap.start());cap.tick(&b,1,64,rate,0);cap.tick(&b,1,64,44100,0);check(cap.phase==Capture::Idle);
    check(cap.start());cap.tick(&b,1,input.size(),rate,1);
    check(!cap.snapshot.valid()&&!Proposal::make(cap.snapshot,1,2).count);
    std::cout<<"Cancel before/during analysis, rate change and silent buffer flag pass\n";
    for(int sr:{44100,48000,96000})for(int hz:{50,60}){
        std::vector<double> x(sr*5),y(x.size());
        for(int i=0;i<int(x.size());++i){x[i]=.055*std::sin(6.283185307179586*hz*i/sr)+(i==sr?.22:0);y[i]=-x[i];}
        check(cap.start());
        for(int i=0;i<sr*5;i+=179){
            double *channels[]={x.data()+i,y.data()+i};
            cap.tick(channels,2,std::min(179,sr*5-i),sr,0);
        }
        auto s=cap.snapshot;check(cap.phase==Capture::Done&&s.hum==hz&&s.clicks==1);
        auto a=Proposal::make(s,3,1);
        check(a.k[AutoHum]&&a.route.valid()&&a.route.id(0)==1&&a.route.id(1)==3);
        std::cout<<sr<<" Hz stereo polarity test detected "<<s.hum<<" Hz and "<<s.clicks<<" impulse\n";
    }
    std::cout<<"PASS"<<std::endl;
}
