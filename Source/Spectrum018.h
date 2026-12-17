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
