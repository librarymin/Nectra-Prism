"""Offline training of the causal desk/speech overlap mask. Full data generated locally.
Run in Source. No evaluation WAV, recorded user data or network downloads used.
"""
from pathlib import Path
import numpy as np, re
from scipy.signal import sosfilt,butter,lfilter,fftconvolve,resample_poly
from sklearn.neural_network import MLPRegressor
from threadpoolctl import threadpool_limits
from TrainVoice import texts_ko,texts,say
from SpeechKO import speak
R=48000
edges=np.array([0,1,2,3,4,5,6,8,10,13,16,20,25,31,39,50,65])
root=Path(__file__).resolve().parent
def existing():
    arrays=re.findall(r'float [wb][012]\[\]=\{([^}]+)\}',(root/'DeskWeights.h').read_text())
    return [np.array([float(a.strip().rstrip('f')) for a in x.split(',') if a.strip()],dtype='f') for x in arrays]
def features(p,weights):
    def lag(x,n):return np.pad(x,((n,0),(0,0)))[:-n]
    def ratio(x,y):return np.clip(.25*np.log((x+1.e-10)/(y+1.e-10)),-3,3)
    def ema(a):return lfilter([a],[1,a-1],p,axis=0)
    fast=ema(.12);slow=ema(.012)
    x=np.column_stack([ratio(p,p.mean(axis=1)[:,None]),ratio(p,fast),ratio(p,slow),
                       ratio(p,lag(p,1)),ratio(p,lag(fast,5)),ratio(p,lag(fast,18))]).astype('f')
    h=x
    for i in range(0,6,2):
        b=weights[i+1];h=np.maximum(h@weights[i].reshape(-1,len(b))+b,0)
    return np.column_stack([x,np.minimum(h,1.25),ratio(fast,lag(fast,38)),ratio(slow,slow.mean(axis=1)[:,None])])
def bands(x):
    z=np.lib.stride_tricks.sliding_window_view(np.pad(x,(96,0)),128)[::32]
    p=abs(np.fft.rfft(z*np.hanning(129)[:-1]))**2
    return np.add.reduceat(p,edges[:-1],axis=1)/np.diff(edges)
def resonant(r,n,mouse):
    y=np.zeros(n);base=r.uniform(2000,5900) if mouse else r.uniform(430,1680)
    attack=r.uniform(.0001,.0018)
    for pos in r.integers(1300,n-7000,size=r.integers(1,8) if mouse else r.integers(5,18)):
        for d,amp in [(0,1),(int(r.uniform(.026,.092)*R),r.uniform(.26,.82))]:
            t=np.arange(min(n-pos-d,4200))/R
            f=base*r.uniform(.68,1.34)
            k=r.uniform(.0006,.0046) if mouse else r.uniform(.003,.016)
            a=r.normal(size=len(t))
            if mouse or r.random()<.32:a=np.diff(a,prepend=0)
            a*=r.uniform(.2,1.3)
            a+=np.cos(2*np.pi*f*t)+r.uniform(.15,.68)*np.sin(2*np.pi*f*r.uniform(1.5,3.5)*t)
            a*=np.exp(-t/k)
            if r.random()<.45:a*=1-np.exp(-t/attack)
            echo=int(r.integers(15,190));a[echo:]+=r.uniform(-.6,.6)*a[:-echo]
            y[pos+d:pos+d+len(t)]+=a*r.uniform(.028,.26)*amp/(np.max(abs(a))+1.e-9)
    return y
def train():
    weights=existing();r=np.random.default_rng(18293)
    speech=[speak(t,v,int(r.integers(128,192)),int(r.integers(37,65))) for v in ('ko','ko+m3','ko+f2') for t in texts_ko]
    speech.extend(say(v,t) for v in ('slt','awb','kal16') for t in texts[:4])
    items=[];n=R*2
    for j in range(260):
        raw=speech[r.integers(len(speech))]
        i=r.integers(max(1,len(raw)-n));x=raw[i:i+n].astype(float);x=np.pad(x,(0,n-len(x)))
        x*=r.uniform(.05,.53)/(np.max(abs(x))+1e-9)
        if j%6==2:x[:]=0
        if r.random()<.44:
            ir=np.zeros(2400);ir[0]=1
            ir[r.integers(65,2400,7)]=r.uniform(-.19,.19,7)
            x=fftconvolve(x,ir)[:n]
        background=r.normal(0,10**r.uniform(-5,-2.1),n)
        background+=lfilter([.16],[1,-.95],r.normal(0,10**r.uniform(-5,-2.3),n))
        k=resonant(r,n,False);m=resonant(r,n,True)
        if j%7 in [1,6]:k*=0
        if j%7 in [3,5,6]:m*=0
        if j%8==0:background*=0
        if j%4==0:
            # Negative examples: frication-like noise bursts with slower onsets.
            for _ in range(3):
                l=int(r.integers(2400,6500));i=int(r.integers(n-l))
                x[i:i+l]+=np.diff(r.normal(0,.013,l+1))*np.hanning(l)
        # Sound from the desk may roll off behind a screen while a fan and
        # microphone self-noise retain their own bandwidth.
        if (j%7)<4:
            filt=butter(int(r.integers(2,6)),r.uniform(3100,13900),fs=R,output='sos')
            k,m=[sosfilt(filt,v) for v in (k,m)]
            if j%4==2:background+=r.normal(0,r.uniform(.00035,.0018),n)
        if j%5 and j%3!=0:
            filt=butter(int(r.integers(1,5)),r.uniform(4800,19700),fs=R,output='sos')
            x,background,k,m=[sosfilt(filt,v) for v in (x,background,k,m)]
        if j%4==1:x,background,k,m=[resample_poly(v,147,160) for v in (x,background,k,m)]
        a,b,c=[bands(v) for v in (x+background,k,m)]
        full=bands(x+background+k+m)
        target=np.column_stack((b/(a+b+c+1.e-9),c/(a+b+c+1.e-9)))
        select=r.random(len(a))<np.where((b+c).sum(axis=1)>.0002,.56,.17)
        items.append((features(full,weights)[select],target[select]))
    X,Y=[np.vstack(a).astype('f') for a in zip(*items)]
    print('frames',X.shape,'targets',Y.shape,flush=True)
    net=MLPRegressor(hidden_layer_sizes=(72,48),max_iter=62,learning_rate_init=.002,
                     batch_size=512,early_stopping=True,random_state=1804,tol=.00045,n_iter_no_change=6,verbose=False)
    net.fit(X,Y)
    print('epochs',net.n_iter_,'train loss',net.loss_,flush=True)
    with open(root/'OverlapWeights.h','w') as f:
        print('#pragma once\nnamespace overlap18 {',file=f)
        for i,(w,b) in enumerate(zip(net.coefs_,net.intercepts_)):
            for key,v in [('w',w),('b',b)]:
                print('inline constexpr float '+key+str(i)+'[]={',file=f)
                for row in v.reshape((-1,8)):print(','.join('%.8ef'%a for a in row)+',',file=f)
                print('};',file=f)
        print('}',file=f)
if __name__=='__main__':
    with threadpool_limits(limits=1):train()
