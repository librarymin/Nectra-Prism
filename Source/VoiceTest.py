"""Deterministic within-run comparisons. Pass 0.10 and 0.11 Render as arguments."""
import sys,subprocess,struct
import numpy as np
from pathlib import Path
from scipy.signal import lfilter,sosfilt,fftconvolve,butter
from scipy.io import wavfile
from SpeechKO import speak
R=48000
dev=['천천히 읽어 주세요. 이 문장은 목소리 확인에 사용합니다.',
     '지금 계신 곳에서 조금 더 앞으로 나와 주세요.',
     '입력 장치의 설정을 다시 한번 확인하겠습니다.',
     '문이 닫혔습니다. 안전하게 출발하겠습니다.']
held=['회의실에서 녹음하고 있습니다. 제 목소리가 또렷하게 들리시나요?',
      '바람이 그치고 나면 자전거를 타고 강변으로 갈 거예요.',
      '다음 정류장은 시청 앞입니다. 내리실 문은 오른쪽입니다.',
      '끝나는 시간이 정해지면 메시지를 남겨 주세요.',
      '새로 산 책을 펼치자 낯선 도시의 지도가 보였습니다.',
      '저쪽 작은 의자에 가방을 잠시 올려 두었어요.',
      'We will have a short break. Please be back before eight.',
      'The next stop is the central station. Watch your step.']
def scene(j,text,testing):
 r=np.random.default_rng((49281 if testing else 9981)+j)
 if j<6: x=speak(text,['ko+f5','ko+m1'][j%2],int(r.integers(137,178)),int(r.integers(40,56)))
 else: x=np.frombuffer(subprocess.check_output(['ffmpeg','-loglevel','error','-f','lavfi','-i','flite=text='+text+':voice=rms','-ar','48000','-ac','1','-f','f32le','-']),'<f')
 x=np.pad(x.astype(float)*.29/max(abs(x)),(R//3,R))
 n=x.size
 t=np.arange(R)/R;rt=[.62,.35,.90,.52,.78,.44,.65,.82][j]
 # Simulated room with several isolated returns and a band-limited late field
 h=sosfilt(butter(2,4900+j*300,fs=R,output='sos'),r.normal(size=R))*np.exp(-6.91*t/rt)
 h[t<.036]=0
 h/=np.linalg.norm(h)
 for i,v in zip([837,1248,2210,2702,3729],[.29,-.24,.18,.11,-.06]):h[i+j*9]+=v
 echo=fftconvolve(x,h)[:n]
 echo*=np.linalg.norm(x)/np.linalg.norm(echo)*[.56,.35,.82,.4,.62,.34,.54,.75][j]
 t=np.arange(n)/R
 z=lfilter([1,.5],[1,-(.92-j*.13)],r.normal(size=n))
 z/=np.std(z)
 z+=.5*np.sin(2*np.pi*(117+3*j+.7*t)*t)
 z*=.2+.8*(.5+.5*np.cos(2*np.pi*t*.62))
 z+=.21*r.normal(size=n)
 z*=np.std(x)/np.std(z)*[.44,.22,.65,.29,.48,.38,.5,.3][j]
 return x,echo,z
def controls(mode,focus,tail):
 return [0,0,1,0,0,0,0,0,0,0,.92,.5,0,0,focus,0,0,tail,0,0,0,0,.9,.5,.5,.32,mode/3]
def process(exe,inputs,mode,focus=.75,tail=.68):
 n=len(inputs[0]);k=np.asarray(controls(mode,focus,tail),'<f').tobytes()
 return np.frombuffer(subprocess.check_output([exe,str(n),str(len(inputs))],input=b''.join(k+x.astype('<f').tobytes() for x in inputs)),'<f').reshape(-1,n)
def measure(x,e,z,outs):
 clean,room,noise,mix=outs
 def energy(v):return np.sum(v.astype(float)**2)+1e-20
 def db(a,b):return 10*np.log10(energy(a)/energy(b))
 def active(v):
  return np.mean(np.pad(v,(0,-len(v)%480)).reshape(-1,480)**2,axis=1)>.009**2
 # Last 50 ms of a voiced segment before at least 60 ms of quiet.
 a=active(x);ends=np.zeros(len(a),bool)
 for i in np.flatnonzero(a):
  if not a[i+1:i+7].any():ends[max(0,i-4):i+1]=True
 mask=np.repeat(a&ends,480)[:len(x)]
 decay=np.repeat(~a,480)[:len(x)] & (np.abs(e)>.001)
 return [db(e+z,mix-x),db(e,room-x),db(z,noise-x),db(e[decay],room[decay]-x[decay]),db(x,clean-x),db(clean[mask],x[mask])]
def run(testing):
 print('Index mode version | mixed error improvement, room only, noise only, quiet reverb, clean SDR, ending energy shift (dB)')
 output=Path(__file__).resolve().parent.parent/'Samples'
 scores=[]
 for j,text in enumerate(held if testing else dev):
  x,e,z=scene(j,text,testing)
  shots=[x,x+e,x+z,x+e+z]
  group=[]
  for mode in [0,2]:
   pair=[]
   for i,exe in enumerate(sys.argv[1:3]):
    ys=process(exe,shots,mode)
    assert np.isfinite(ys).all()
    metrics=measure(x,e,z,ys)
    print(j,['Monitor','HQ'][mode//2],['0.10','0.11'][i],*(round(float(v),3) for v in metrics),flush=True)
    pair.append(metrics)
    if j==0 and mode==2 and testing:
     for name,v in [('Room-Clean',x),('Room-Mix',shots[-1]),('Room-01'+str(i),ys[-1])]:
      assert max(abs(v))<.99
      wavfile.write(output/(name+'.wav'),R,(v*32767).round().astype('<i2'))
     (output/'Voice-HQ.qtp').write_bytes(struct.pack('<II28d',0x51545034,11,*controls(2,.75,.68),1))
   group.append(pair)
  scores.append(group)
 a=np.array(scores)
 print('mean across clips, rows Monitor 0.10/0.11, HQ 0.10/0.11')
 print(a.mean(0).reshape(4,6).round(3))
 print('Mixed improvements by mode',np.sum(a[:,:,1,0]>a[:,:,0,0],axis=0),'out of',len(a))
 print('Korean means',a[:6].mean(0).reshape(4,6).round(3))
if __name__=='__main__':run('--test' in sys.argv)
