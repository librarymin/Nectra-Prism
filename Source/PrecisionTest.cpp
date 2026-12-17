#include "Precision.h"
#include <fstream>
#include <iostream>
using namespace deskapp;
#define TEST(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<" "<<#x<<std::endl;std::exit(1);}}while(0)
Audio wav(const char* name){
 std::ifstream f(name,std::ios::binary);Bytes b(std::istreambuf_iterator<char>(f),{});return decode(b.data(),b.size());
}
double err(const Vec& x,const Vec& r){
 double d=0;for(size_t i=0;i<x.size();i++)d+=std::pow(double(x[i]-r[i]),2);return d;
}
double gain(const Sound& x,const Sound& y,const Sound& r){
 return 10*std::log10(err(x.x[0],r.x[0])/err(y.x[0],r.x[0]));
}
void outside(const Sound& a,const Sound& y,Span s){
 for(int c=0;c<a.nc;c++)for(int i=0;i<a.n();i++){
   TEST(std::isfinite(y.x[c][i]));
   if(i<s.a||i>=s.b)TEST(a.x[c][i]==y.x[c][i]);
 }
}
void save(const char* name,const Sound& y){
 auto b=encode(y,true);std::ofstream out(name,std::ios::binary);out.write((char*)b.data(),b.size());TEST(out.good());
}
int main(int argc,char**)try{
 Work job;auto demo=wav("../Samples/Interference.wav"),ref=wav("../Samples/Room-Clean.wav");
 Region r;r.span={86880,103200};r.low=3020;r.high=3570;
 auto y=precisionEdit(*demo,r,job);
 outside(*demo,*y,r.span);std::cout<<"Smart, example global error reduction "<<gain(*demo,*y,*ref)<<" dB"<<std::endl;
 TEST(gain(*demo,*y,*ref)>15);if(argc>1)save("../Samples/Smart-016.wav",*y);
 r.tool=Tool::Brush;r.ink={{300,{{86880,3295},{103200,3295}}}};r.span=r.inkBounds(*demo);
 auto z=precisionEdit(*demo,r,job);outside(*demo,*z,r.span);
 std::cout<<"Brush, global error reduction "<<gain(*demo,*z,*ref)<<" dB"<<std::endl;
 TEST(gain(*demo,*z,*ref)>10);if(argc>1)save("../Samples/Brush-016.wav",*z);
 r.ink.push_back(r.ink[0]);TEST(precisionEdit(*demo,r,job)->x[0]==z->x[0]);
 std::reverse(r.ink[0].pts.begin(),r.ink[0].pts.end());r.ink.resize(1);TEST(precisionEdit(*demo,r,job)->x[0]==z->x[0]);
 r.ink={{260,{{93000,3080},{93000,3800}}},{140,{{97000,3350}}}};r.span=r.inkBounds(*demo);
 auto dot=precisionEdit(*demo,r,job);outside(*demo,*dot,r.span);TEST(dot->x[0]!=demo->x[0]);
 std::cout<<"Overlapping, reverse, vertical and point strokes pass"<<std::endl;
 Sound clean;clean.nc=2;for(int i=0;i<48000;i++){
  clean.x[0].push_back(.12f*std::sin(precision::tau*i*997/48000));clean.x[1].push_back(0);
 }
 auto gap=clean;std::fill(gap.x[0].begin()+19200,gap.x[0].begin()+21120,0);
 r.tool=Tool::Phase;r.span={19200,21120};r.low=750;r.high=1250;
 auto filled=precisionEdit(gap,r,job);outside(gap,*filled,r.span);
 std::cout<<"Phase, 997 Hz calibration / 40 ms dropout, error reduction "<<gain(gap,*filled,clean)<<" dB"<<std::endl;
 TEST(gain(gap,*filled,clean)>6&&filled->x[1]==clean.x[1]);
 r.span={0,1920};outside(gap,*precisionEdit(gap,r,job),r.span);
 r.span=gap.full();try{precisionEdit(gap,r,job);TEST(false);}catch(const Str&){}
 job.cancel=true;try{precisionEdit(gap,r,job);TEST(false);}catch(const Str&){}
 std::cout<<"Stereo isolation, boundaries, missing context and cancellation pass"<<std::endl;
 Document d;d.open(demo);
 std::vector<Vec> states{d.current->x[0]};
 for(int i=0;i<48;i++){
  d.selection={100+i,200+i};auto next=std::make_shared<Sound>(*d.current);
  for(int j=d.selection.a;j<d.selection.b;j++)next->x[0][j]+=float(.0001*(i+1));
  d.commit(next);states.push_back(d.current->x[0]);if(i==15)d.markSaved();
 }
 TEST(d.history.size()==40&&d.evicted==8&&d.used==16000);
 for(int i=47;i>=8;i--){d.back();TEST(d.current->x[0]==states[i]&&d.dirty()==(i!=16));}
 TEST(!d.canUndo());
 for(int i=9;i<=48;i++){d.forward();TEST(d.current->x[0]==states[i]);}
 d.jump(8);TEST(!d.dirty());d.jump(7);d.selection={100,245};
 auto n=std::make_shared<Sound>(*d.current);n->x[0][144]=.123f;d.commit(n);
 TEST(!d.canRedo()&&d.dirty()&&d.original->x[0]==states[0]);
 d.open(demo);TEST(!d.canRedo()&&!d.canUndo()&&!d.dirty());
 std::cout<<"40-level undo/redo exact, 8 evictions, saved revision, jump, branch, reopen pass"<<std::endl;
 std::cout<<"PASS"<<std::endl;
}catch(const Str& msg){std::wcerr<<msg<<std::endl;return 1;}
