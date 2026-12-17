"""Reproduce tests on Linux. Run with paths to Prism 0.10 Render and current Render. Needs SpeechKO deps plus Flite."""
import numpy as np, sys,subprocess
from pathlib import Path
from scipy.signal import sosfilt,butter
from scipy.io import wavfile
from SpeechKO import speak
R=48000
dev=['게임 소리가 커도 제 목소리가 선명하게 들리나요?','시작 버튼을 클릭하고 천천히 채팅을 입력하겠습니다.','창문을 살짝 열어 주세요. 바람이 정말 시원하네요.','테스트 하나 둘 셋. 마우스 버튼을 두 번 눌렀습니다.']
held=['잘 들리세요? 지금 키보드를 치면서 동시에 말하고 있습니다.','첫 번째 사진과 세 번째 사진을 차례대로 선택해 주세요.','잠시 후 다시 접속할게요. 혹시 목소리가 끊기지는 않나요?','산책을 마치고 집에 도착했을 때 시계는 열 시를 가리켰어요.','새 책상 옆에는 작은 서랍이 두 칸 있습니다.','오늘 저녁 일곱 시쯤 같이 게임을 시작할까요?']
def speech(text,j):
 if j<6:return speak(text,['ko+m1','ko+f5'][j%2],(158,141,161,176,148,163)[j],(49,56,39,47,37,52)[j])
 return np.frombuffer(subprocess.check_output(['ffmpeg','-loglevel','error','-f','lavfi','-i','flite=text='+text+':voice=rms','-ar','48000','-ac','1','-f','f32le','-']),'<f4')
def noise(r,x,j):
 n=len(x);tt=np.arange(n)/R
 room=.00165*np.sin(2*np.pi*tt*(145+.45*tt))+.0012*r.normal(size=n)+sosfilt(butter(2,950,fs=R,output='sos'),r.normal(0,.007,n))
 def hits(mouse):
  a=np.zeros(n);f0=r.uniform(2700,5200) if mouse else r.uniform(540,1400)
  for sec in np.arange(2.44,n/R-.24,.37 if mouse else .168):
   for delay,A in [(0,1),(.071,.5)]:
    start=int(R*(sec+delay+r.uniform(-.03,.03)))
    t=np.arange(3000)/R
    f=f0*r.uniform(.79,1.28)
    h=r.normal(size=t.size)
    if mouse:h=np.diff(h,prepend=0)
    w=r.uniform(.001,.0029) if mouse else r.uniform(.004,.011)
    q=.42*h+np.cos(2*np.pi*f*t)+.37*np.cos(2*np.pi*f*2.21*t)
    q*=np.exp(-t/w);q[50:]+=.35*q[:-50]
    if j%3==1:q=sosfilt(butter(3,6500,fs=R,output='sos'),q)
    if j%3==2:q=sosfilt(butter(2,10500,fs=R,output='sos'),q)
    q*=A*r.uniform(.065,.19)/np.max(abs(q))
    a[start:start+len(q)]+=q
  return a
 return room,hits(False),hits(True)
def process(exe,v):
 k=[0,0,1,.60,0,0,0,0,1,0,.92,.5,0,0,0,0,0,.20,0,0,.80,.80,.90,.50,.50,.32,0]
 n=len(v[0]);src=b''.join(np.array(k,dtype='<f').tobytes()+x.astype('<f').tobytes() for x in v)
 return np.frombuffer(subprocess.check_output([exe,str(n),str(len(v))],input=src),dtype='<f').reshape(-1,n)
def evaluate(old,new,testing=False):
 messages=held+['It is a quiet place with a desk next to the kitchen.','Please check the microphone while I type this message.'] if testing else dev
 rows=[];out=Path(__file__).resolve().parent.parent/'Samples'
 print('Index, version, active+overlap, mixed, keyboard, mouse, fan, clean speech SDR, clean speech power delta (dB)')
 for j,text in enumerate(messages):
  r=np.random.default_rng((14123 if testing else 15342)+j)
  a=speech(text,j).astype(float)
  x=np.pad(.28*a/max(abs(a)),(R*5//2,R//2))
  fan,keys,mouse=noise(r,x,j)
  inputs=[x+fan+keys+mouse,x+keys,x+mouse,x+fan,x]
  def mask(x,threshold):
   return np.repeat(np.mean(np.pad(x,(0,(-len(x))%480)).reshape(-1,480)**2,axis=1)>threshold**2,480)[:len(x)]
  active=mask(x,.012)&mask(keys+mouse,.006)
  window=np.arange(len(x))>=round(2.3*R)
  def energy(z):return (z**2).sum()+1e-20
  pair=[]
  for name,exe in [('Prism0.10',old),('Prism0.11',new)]:
   y=process(exe,inputs)
   def delta(z,m):return 10*np.log10(energy((inputs[z]-x)[m])/energy((y[z]-x)[m]))
   metrics=[delta(0,active)]+[delta(i,window) for i in range(4)]+[10*np.log10(energy(x)/energy(y[4]-x)),10*np.log10(energy(y[4])/energy(x))]
   print(j,name,*[round(v,3) for v in metrics],flush=True)
   pair.append(metrics)
  rows.append(pair)
 a=np.array(rows)
 print('Korean mean dB',np.round(a[:6].mean(axis=0),4))
 print('Mean dB rows for old and new',np.round(a.mean(axis=0),3))
 print('Overlap wins',sum(a[:,1,0]>a[:,0,0]),'of',len(a))
if __name__=='__main__':evaluate(sys.argv[1],sys.argv[2],'--test' in sys.argv)
