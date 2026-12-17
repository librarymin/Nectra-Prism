"""Local synthetic speech and mechanical noise fixtures. No downloads."""
import numpy as np, subprocess as sp
from scipy.signal import butter,sosfilt,resample_poly
from scipy.io import wavfile
from pathlib import Path
from functools import lru_cache
R=48000
samples=Path(__file__).resolve().parents[1]/'Samples'
@lru_cache(None)
def speech(v,t):
 return np.frombuffer(sp.check_output(['ffmpeg','-loglevel','error','-f','lavfi','-i','flite=text='+t+':voice='+v,'-ar',str(R),'-ac','1','-f','f32le','-']),'<f4').astype(float)
def scene(r,x,kind,rate,held=False):
 n=len(x);z=np.zeros(n)
 fan=sosfilt(butter(2,r.uniform(700,2200),fs=R,output='sos'),r.normal(0,r.uniform(.0004,.005),n))
 fan+=r.normal(0,10**r.uniform(-5,-3.1),n)
 f0=r.uniform(340,1500) if kind in (0,3) else r.uniform(1800,5500)
 step=[.112,.202,.031,.054][kind]
 for start in np.arange(.13,n/R-.15,step*r.uniform(.75,1.3)):
    if kind==2 and int(start*3)%3==1:continue
    i=int(R*(start+r.uniform(-.28,.28)*step))
    for delta,weight in [(0,1)]+([] if kind==2 else [(int(R*r.uniform(.024,.079)),r.uniform(.22,.68))]):
        j=i+delta
        t=np.arange(min(3100,n-j))/R
        f=f0*r.uniform(.78,1.29)
        life=r.uniform(.004,.015) if kind in (0,3) else r.uniform(.001,.004)
        nn=r.standard_normal(len(t))
        if kind in (1,2):nn=np.diff(nn,prepend=0)
        src=nn*r.uniform(.3,1.2)+np.cos(2*np.pi*f*t)+.39*np.sin(2*np.pi*f*r.uniform(1.55,2.3)*t)
        if held:
            src=.68*src+.67*np.cos(2*np.pi*t*f*(1.18+4*t))
            src[89:]-=.42*src[:-89]
        src*=np.exp(-t/life)
        if r.random()<.5:src*=1-np.exp(-t/r.uniform(.00005,.00096))
        src[207:]+=.22*src[:-207]
        z[j:j+len(t)]+=weight*r.uniform(.035,.19)*src/max(abs(src))
 z=sosfilt(butter(3,r.uniform(4900,18200),fs=R,output='sos'),z)
 if rate!=R:return [resample_poly(a,rate,R) for a in (x,fan,z)]
 return x,fan,z
