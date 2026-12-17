"""Independent post-training test, both Linux VST3 bundles in Pedalboard. No learned room profile."""
import sys
from pathlib import Path
import numpy as np
from scipy.signal import butter,sosfilt
from pedalboard import load_plugin
from SpeechKO import speak
from TrainVoice import say
R=48000
texts=['내일 오후에는 비가 올 수 있으니 우산을 챙기세요.',
       '카메라 옆에 놓인 작은 메모지를 찾아 주세요.',
       '지금 음성 채널에 몇 명이나 들어와 있나요?',
       '이 창을 닫은 다음 처음 화면으로 돌아가세요.',
       '사진을 찍고 색상과 밝기를 조절했습니다.',
       '커피를 마시다가 갑자기 전화가 왔습니다.',
       'Did the package arrive on time this morning?',
       'You can check the mailbox on your way back.']
def fixture(j):
 r=np.random.default_rng(120157+j)
 v=speak(texts[j],['ko+m5','ko+f1','ko+m6'][j%3],148+4*j,43+2*j) if j<6 else say('rms',texts[j])
 x=np.pad(v.astype(float)*[.35,.14,.23,.32][j%4]/max(abs(v)),(12000,18000))
 # A filtered contact followed by separate case resonance and release, plus colored noise.
 n=len(x);z=np.zeros(n);t=np.arange(3400)/R
 for at in np.arange(13500,n-10000,5120+491*j):
    m=r.random()<.27
    f=r.uniform(2550,5100) if m else r.uniform(370,1610)
    q=butter(2,[f*.66,f*1.85],btype='bandpass',fs=R,output='sos')
    src=sosfilt(q,r.normal(0,1,len(t)))*np.exp(-t/(.003 if m else .008))
    src+=.6*np.sin(2*np.pi*f*t)*np.exp(-t/.012)+.3*r.normal(size=len(t))*np.exp(-t/.0016)
    src[238:]+=.24*src[:-238]
    for delta,amp in [(0,1),(r.integers(1400,4400),.47)]:
        i=int(at+delta)
        z[i:i+len(t)]+=amp*r.uniform(.055,.165)*src/max(abs(src))
 back=sosfilt(butter(2,1900,fs=R,output='sos'),r.normal(0,.0028,n))
 return x.astype('f'),z,back
def active(v,th):
 return np.repeat((np.mean(np.pad(v,(0,(-len(v))%480)).reshape(-1,480)**2,axis=1)>th*th),480)[:len(v)]
def db(x,y):return 10*np.log10((np.sum(x.astype(float)**2)+1e-18)/(np.sum(y.astype(float)**2)+1e-18))
def test(a,b):
 hosts=[load_plugin(str(Path(p).resolve())) for p in (a,b)]
 print('Linux VST3 / 48 kHz / 64 frames / Discord startup / no room learning')
 print('index old overlap dB, new overlap dB, old whole dB, new whole dB, old clean SDR, new clean SDR')
 rows=[]
 for i in range(len(texts)):
    x,z,fan=fixture(i);mix=(x+z+fan).astype('f')
    overlap=active(x,.012)&active(z,.006);assert overlap.any()
    wet=[p.process(mix,R,buffer_size=64) for p in hosts]
    clean=[p.process(x,R,buffer_size=64) for p in hosts]
    assert all(y.shape==x.shape and np.isfinite(y).all() for y in wet+clean)
    assert max(abs(wet[0]-wet[1]))>.0001
    row=[db((mix-x)[overlap],(y-x)[overlap]) for y in wet]+[db(mix-x,y-x) for y in wet]+[db(x,y-x) for y in clean]
    rows.append(row);print(i,*np.round(row,3),flush=True)
 a=np.asarray(rows);print('means',np.round(a.mean(axis=0),4))
 print('Overlap improved',sum(a[:,1]>a[:,0]),'of',len(a),'clean SDR improved',sum(a[:,5]>a[:,4]),'of',len(a))
if __name__=='__main__':test(*sys.argv[1:3])
