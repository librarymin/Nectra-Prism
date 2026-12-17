"""Causal two-head mask training. Linux with eSpeak NG, FFmpeg/Flite and sklearn."""
import numpy as np
from scipy.signal import fftconvolve,lfilter,butter,sosfilt
from SpeechKO import speak
from subprocess import check_output
from sklearn.neural_network import MLPRegressor
from threadpoolctl import threadpool_limits
R=48000
texts=['Please start reading at the top of this page. Give me just a second to set the levels.',
'Now we can begin. Listen to the rain against the window. The air is cold inside.',
'Can you hear the sound of my voice? Take a break and give the test another try.',
'The red fox jumped over the little fence. They were drinking tea and talking.',
'People keep asking questions about this change. I think the answer is very simple.',
'She turned to the light and tried to open the door. This is just a test.']
texts_ko=[
'오늘 아침에는 창문을 열어 두고 책상 위를 깨끗하게 정리했습니다.',
'지금부터 두 사람이 차례대로 이야기를 시작하겠습니다. 잘 들리시나요?',
'작은 소리도 놓치지 않도록 천천히 또박또박 읽어 주세요.',
'수업이 끝나면 친구들과 점심을 먹고 도서관에 갈 예정입니다.',
'컴퓨터를 켜고 새로운 문서를 만들어 자세하게 기록했습니다.',
'창밖에 비가 내리고 선선한 바람이 불기 시작했어요.',
'시청 앞에서 택시를 타고 기차역까지 같이 가실래요?',
'축구 경기 시작 시간이 조금 늦어졌다는 소식을 들었어요.',
'수요일 오후 세 시에 회의실에서 뵙겠습니다. 필요한 자료를 준비하세요.',
'켜진 표시등을 확인하고 다시 천천히 말씀해 주세요.']
def say(voice,t):
 return np.frombuffer(check_output(['ffmpeg','-loglevel','error','-f','lavfi','-i','flite=text='+t+':voice='+voice,'-ar',str(R),'-ac','1','-f','f32le','-']),'<f4').copy()
E=np.array([0,1,2,3,4,5,6,7,8,9,11,13,15,18,21,25,30,36,43,52,65])
def features(p,dt):
 def ema(t):
  a=1-np.exp(-dt/t)
  return lfilter([a],[1,a-1],p,axis=0)
 def ratio(x,y):return np.clip(np.log((x+1e-10)/(y+1e-10))*.25,-3,3)
 fast=ema(.019);slow=ema(.24);lag=max(1,int(.041/dt+.5))
 prev=np.vstack((np.zeros((lag,20)),fast[:-lag]))
 return np.column_stack([ratio(p,p.mean(axis=1,keepdims=True)),ratio(p,fast),ratio(p,slow),ratio(fast,prev),ratio(slow,slow.mean(axis=1,keepdims=True)),ratio(fast,slow)])
def normal(x):return x/(np.mean(x*x)+1.e-18)**.5
def mix(r,src,j):
 n=R*2;a=int(r.integers(0,max(1,len(src)-n)))
 x=src[a:a+n].astype(float)
 x=np.pad(x,(0,n-len(x)))
 if r.random()<.5:x=lfilter([1,-r.uniform(.25,.94)],[1],x)
 x[:r.integers(0,6800)]=0;x[-r.integers(500,14500):]=0
 if j%3==0:
  i=r.integers(15000,65000);x[i:i+r.integers(1200,14800)]=0
 x=x/(np.max(abs(x))+1.e-8)*r.uniform(.065,.72)
 # Convolve diffuse late energy and a few sparse specular reflections.
 rt=r.uniform(.14,1.24)
 t=np.arange(int(rt*R))/R
 h=r.normal(size=len(t))*np.exp(-6.91*t/rt)
 h[t<r.uniform(.012,.043)]=0
 h=sosfilt(butter(2,r.uniform(2500,16500),fs=R,output='sos'),h)
 for _ in range(5):
  k=int(R*r.uniform(.017,.092));h[k]+=r.normal()*6
 y=normal(fftconvolve(x,h)[:n])*np.std(x)*10**r.uniform(-1.18,.06)
 if j%5==0 or j%11==0:y*=0
 z=lfilter([1],[1,-r.uniform(-.65,.998)],r.normal(size=n))
 if j%4==1:z=sosfilt(butter(2,r.uniform(500,6000),fs=R,output='sos'),z)
 z=normal(z);t=np.arange(n)/R
 if j%3==0:z+=r.uniform(.25,2)*np.sin(2*np.pi*r.uniform(60,1100)*t)
 if j%4==0:z*=.1+np.sin(t*r.uniform(1.5,10))**2
 if j%4==2:
  for k in range(7):
   i=int(r.integers(n-2400));z[i:i+2400]+=r.normal(0,4,2400)*np.exp(-t[:2400]*180)
 z=normal(z)*np.std(x)*10**r.uniform(-1.7,.38)
 if j%5==1 or j%11==0:z*=0
 if j%13==2:x*=0;y*=0
 return x,y,z
def train():
 r=np.random.default_rng(90211)
 voices=[speak(t,v,int(r.integers(133,180)),int(r.integers(38,60))) for v in ['ko','ko+f2','ko+m3'] for t in texts_ko]
 voices.extend(say(v,t) for v in ['slt','awb','kal16'] for t in texts)
 examples=[]
 for j in range(600):
  x,y,z=mix(r,voices[r.integers(len(voices))],j)
  N=[128,512,1024,1024,4096,512][j%6];hop=N//4
  w=np.hanning(N+1)[:-1];edges=E*N//128;edges[-1]=N//2+1
  def bands(a):
   power=abs(np.fft.rfft(np.lib.stride_tricks.sliding_window_view(np.pad(a,(N-hop,0)),N)[::hop]*w))**2
   return np.add.reduceat(power,edges[:-1],axis=1)/np.diff(edges)
  p=bands(x+y+z);vx,vy,vz=map(bands,(x,y,z))
  total=vx+vy+vz+1.e-10
  ix=r.random(len(p))<min(1,430/len(p))
  examples.append((features(p,hop/R)[ix],np.c_[vz/total,vy/total][ix]))
 X,Y=[np.vstack(a).astype('f') for a in zip(*examples)]
 print('frames',X.shape,flush=True)
 net=MLPRegressor(hidden_layer_sizes=(112,72),max_iter=100,batch_size=512,learning_rate_init=.002,early_stopping=True,random_state=1101,tol=.00025,n_iter_no_change=9)
 with threadpool_limits(limits=1):net.fit(X,Y)
 print('epochs',net.n_iter_,'loss',net.loss_,flush=True)
 with open('VoiceWeights.h','w') as f:
  print('#pragma once\nnamespace vocal {',file=f)
  print('inline constexpr int edges[]={'+','.join(map(str,E))+'};',file=f)
  for i,(w,b) in enumerate(zip(net.coefs_,net.intercepts_)):
   for name,v in [('w',w),('b',b)]:
    print('inline constexpr float '+name+str(i)+'[]={',file=f)
    for row in v.reshape((-1,8)):print(','.join(('%.8ef'%x) for x in row)+',',file=f)
    print('};',file=f)
  print('}',file=f)
if __name__=='__main__':train()
