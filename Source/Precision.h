#pragma once
#include "DesktopCore.h"
#include <map>
namespace deskapp {
enum class Tool {Smart,Phase,Reduce,Brush};
inline const wchar_t* toolLabel(Tool t){
    switch(t){
        case Tool::Smart:return L"돌출음 억제";
        case Tool::Phase:return L"위상 보간";
        case Tool::Reduce:return L"대역 감쇠";
        default:return L"브러시";
    }
}
struct InkPoint{int sample;double hz;};
struct Stroke{int radius;std::vector<InkPoint> pts;};
struct Region{
    Tool tool=Tool::Smart;
    Span span{};
    double low=0,high=0;
    int depth=24,radius=240,margin=3,blend=100;
    std::vector<Stroke> ink;
    size_t points=0;
    void clear(){ink.clear();points=0;}
    void removeLast(){if(!ink.empty()){points-=ink.back().pts.size();ink.pop_back();}}
    bool brush()const{return tool==Tool::Brush;}
    Span inkBounds(const Sound& a)const{
        int l=a.n(),r=0;
        for(auto& s:ink)for(auto& p:s.pts){l=std::min(l,p.sample);r=std::max(r,p.sample);}
        // Restrict fades and the undo patch to the footprint of the FFT.
        constexpr int pad=SpectrumFFT::N/2+SpectrumFFT::H;
        return {std::max(0,l-pad),std::min(a.n(),r+pad)};
    }
};
namespace precision {
using C=SpectrumFFT::Z;
constexpr int N=SpectrumFFT::N,H=SpectrumFFT::H,B=N/2+1;
constexpr double tau=6.283185307179586;
using Frame=std::array<C,B>;
struct Reference{
    double phase=0,slope=0,coherence=0;
    float level=0,typical=0;
};
using Profile=std::array<Reference,B>;
inline bool summarize(SpectrumFFT& f,const Vec& x,int start,int sign,Profile& p){
    std::vector<Frame> frames;
    for(int i=0;i<5;i++){
        int from=start+sign*i*H;
        if(from<0||from+N>int(x.size()))break;
        f.read(x,from);frames.emplace_back();std::copy_n(f.z,B,frames.back().begin());
    }
    if(frames.empty())return false;
    for(int k=0;k<B;k++){
        double omega=tau*k/N,total=0;
        std::complex<double> phasor{};
        std::array<float,5> mags{};
        for(size_t j=0;j<frames.size();j++){
            mags[j]=std::abs(frames[j][k]);
            if(j){
                double dt=sign*(std::arg(frames[j][k])-std::arg(frames[j-1][k]))-omega*H;
                double weight=double(mags[j])*mags[j-1];
                phasor+=std::polar(weight,dt);total+=weight;
            }
        }
        auto& v=p[k];v.phase=std::arg(frames.front()[k]);v.slope=omega+std::arg(phasor)/H;
        v.coherence=std::abs(phasor)/(total+1.e-20);v.level=mags[0];
        std::sort(mags.begin(),mags.begin()+frames.size());
        v.typical=mags[frames.size()/2];v.level=std::min(v.level,2*v.typical+1.e-10f);
    }
    return true;
}
inline C phasePatch(const Reference& a,const Reference& b,int c,int lc,int rc,double t){
    double p=a.phase+a.slope*(c-lc),q=b.phase+b.slope*(c-rc),w=t*t*(3-2*t);
    if(std::min(a.coherence,b.coherence)<.78||std::abs(a.slope-b.slope)*(rc-lc)>tau*.5)
        return C(std::polar(double(a.level)*(1-w),p)+std::polar(double(b.level)*w,q));
    return C(std::polar((1-w)*a.level+w*b.level,p+w*std::remainder(q-p,tau)));
}
inline void synth(SpectrumFFT& f,Vec& y,int c,Span s,int fade){
    f.z[0].imag(0);f.z[N/2].imag(0);
    for(int k=1;k<N/2;k++)f.z[N-k]=std::conj(f.z[k]);
    f.fft(true);
    int start=c-N/2;
    for(int i=std::max(s.a,start);i<std::min(s.b,start+N);i++){
        double w=std::min({1.,(i-s.a+.5)/fade,(s.b-i-.5)/fade});
        double edge=w>=1?1:.5-.5*std::cos(.5*tau*w);
        y[i]+=float(f.z[i-start].real()*f.win[i-start]*edge/(1.5*N));
    }
}
inline Audio interpolate(const Sound& a,const Region& region,Work& job){
    Span s=region.span;a.verify(s);
    bool phase=region.tool==Tool::Phase;
    require(s.size()>=64&&region.high>region.low,L"스펙트럼에서 더 넓은 영역을 선택하세요.");
    require(!phase||s.size()<=a.rate*2,L"위상 보간은 2초 이하의 짧은 구간에 사용하세요.");
    require(!phase||s.a>=N||a.n()-s.b>=N,L"위상 보간에 필요한 앞뒤 소리가 부족합니다.");
    int first=std::clamp(int(std::floor(region.low*N/a.rate)),0,B-1);
    int last=std::clamp(int(std::ceil(region.high*N/a.rate)),first,B-1);
    require(phase||first>=3||last<B-3||s.a>=N||a.n()-s.b>=N,L"선택 범위 주위에 참조할 소리가 필요합니다.");
    auto y=std::make_shared<Sound>(a);
    float margin=std::pow(10.f,region.margin/20.f);
    int fade=std::max(1,std::min(a.rate/250,int(s.size()*.15)));
    SpectrumFFT f;
    for(int ch=0;ch<a.nc;ch++){
        auto& x=a.x[ch];Profile pre{},post{};
        bool left=summarize(f,x,s.a-N,-1,pre),right=summarize(f,x,s.b,1,post);
        int lc=s.a-N/2,rc=s.b+N/2;
        if(!left)pre=post;
        if(!right)post=pre;
        for(int c=s.a-N/2+H;c<s.b+N/2;c+=H){
            f.read(x,c-N/2);
            double t=std::clamp(double(c-lc)/(rc-lc),0.,1.);
            float floor=0;
            if(!phase){
                float guard[18];int n=0;
                for(int j=3;j<=11;j++)for(int z:{first-j,last+j})if(z>=0&&z<B)guard[n++]=std::abs(f.z[z]);
                if(n){std::sort(guard,guard+n);floor=guard[n/2];}
            }
            for(int k=0;k<B;k++){
                if(k<first||k>last){f.z[k]=0;continue;}
                C u=f.z[k];auto& l=pre[k];auto& r=post[k];
                if(phase){
                    C target=phasePatch(l,r,c,left?lc:rc,right?rc:lc,t);
                    f.z[k]=(target-u)*(region.blend*.01f);
                }else{
                    float expected=left||right?float(std::sqrt((1-t)*l.typical*l.typical+t*r.typical*r.typical)):floor;
                    float threshold=margin*std::max(expected,.72f*std::min(floor,3*expected+1.e-7f));
                    float ratio=std::min(1.f,threshold/(std::abs(u)+1.e-15f));
                    float edge=last-first<4?1.f:std::min({1.f,(k-first+1)*.5f,(last-k+1)*.5f});
                    f.z[k]=u*((ratio-1)*edge);
                }
            }
            synth(f,y->x[ch],c,s,fade);
            job.step(int(99.*(ch+t)/a.nc));
        }
    }
    return y;
}
// Rasterize only frames touched by the stroke. Max-combine overlapping strokes.
struct Stamp{float lo,hi,half,opacity;};
using Stamps=std::map<int,std::vector<Stamp>>;
inline Stamps raster(const Sound& a,const Region& r,Work& job){
    Stamps stamps;size_t count=0;double bins=double(N)/a.rate;
    for(auto& path:r.ink)for(size_t j=0;j<path.pts.size();j++){
        auto p=path.pts[j],q=path.pts[std::min(j+1,path.pts.size()-1)];
        if(q.sample<p.sample)std::swap(p,q);
        double l=double(p.sample)/H,h=double(q.sample)/H;
        for(int t=int(std::floor(l))-1;t<=int(std::ceil(h))+1;t++){
            float opacity=float(std::clamp(2.-std::max(l-t,t-h),0.,1.));if(opacity<=0)continue;
            if((count++&255)==0)job.step(1);
            require(count<600000,L"브러시 경로가 깁니다. 나눠서 적용하세요.");
            auto hz=[&](double pos){return p.hz+(q.hz-p.hz)*std::clamp((pos-l)/(h-l),0.,1.);};
            double u=l==h?p.hz:hz(t-.5),v=l==h?q.hz:hz(t+.5);
            stamps[t*H].push_back({float(std::min(u,v)*bins),float(std::max(u,v)*bins),float(std::max(1.5,path.radius*bins)),opacity});
        }
    }
    return stamps;
}
inline Audio brush(const Sound& a,const Region& r,Work& job){
    require(!r.ink.empty(),L"스펙트럼에서 줄일 소리를 그려 주세요.");
    auto stamps=raster(a,r,job);auto y=std::make_shared<Sound>(a);
    SpectrumFFT f;float cut=1-std::pow(10.f,-r.depth/20.f);size_t done=0;
    for(auto& item:stamps){
        int c=item.first;float mask[B]{};
        for(auto z:item.second){
            int lo=std::max(0,int(std::floor(z.lo-z.half))),hi=std::min(B-1,int(std::ceil(z.hi+z.half)));
            for(int k=lo;k<=hi;k++){
                float w=std::clamp(3.5f*(1-std::max({0.f,z.lo-k,k-z.hi})/z.half),0.f,1.f);
                mask[k]=std::max(mask[k],z.opacity*w*w*(3-2*w));
            }
        }
        for(int ch=0;ch<a.nc;ch++){
            f.read(a.x[ch],c-N/2);
            for(int k=0;k<B;k++)f.z[k]*=-cut*mask[k];
            synth(f,y->x[ch],c,r.span,1);
        }
        job.step(2+int(97.*++done/stamps.size()));
    }
    return y;
}
} // namespace precision
inline Audio precisionEdit(const Sound& a,const Region& r,Work& job){
    job.step(0);a.verify(r.span);
    if(r.brush())return precision::brush(a,r,job);
    if(r.tool==Tool::Reduce)return attenuate(a,r.span,r.low,r.high,r.depth,job);
    return precision::interpolate(a,r,job);
}
} // namespace deskapp
