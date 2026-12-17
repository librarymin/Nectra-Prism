"""Fixed held-out speech and simulated desk noise. Receives two native test hosts."""
import sys,struct,subprocess
from pathlib import Path
import numpy as np
from scipy.signal import sosfilt,butter,resample_poly
from scipy.io import wavfile
from SpeechKO import speak
from TrainVoice import say
root=Path(__file__).resolve().parent.parent
R=48000
utterances=[
 '제 목소리가 잘 전달되는지 잠깐 확인해 볼게요.',
 '새 키보드로 채팅하면서 마우스를 누르고 있습니다.',
 '지금 화면에서 맨 아래에 있는 숫자를 읽어 보세요.',
 '저쪽 창문 옆에 있던 의자가 어디로 갔을까요?',
 '어제 녹음한 파일을 처음부터 천천히 재생해 주세요.',
 '회의가 끝나고 나서 다시 연락을 드리겠습니다.',
 '버스를 놓치지 않으려면 지금 바로 출발합시다.',
 '같이 접속한 친구가 잠깐 자리를 비웠습니다.',
 'Check the next folder for the document I sent you.',
 'The keys on the desk are next to the small blue box.',
 'I will be right back after a short break.',
 'We should have enough time to go to the station.']
def scene(j):
 rng=np.random.default_rng(639512+j)
 raw=speak(utterances[j],['ko+f4','ko+m2','ko+f3','ko+m4'][j%4],142+5*j,39+3*j) if j<8 else say('rms',utterances[j])
 voice=.26*raw.astype(float)/np.max(np.abs(raw))
 x=np.pad(voice,(int(2.5*R),R//3));n=len(x);t=np.arange(n)/R
 fan=sosfilt(butter(2,1250,fs=R,output='sos'),rng.normal(0,.006,n))
 fan+=rng.normal(0,.0008,n)+.0017*np.sin(2*np.pi*(113*t+t**2))
 fan*=1+.3*np.sin(t*3.5)
 def events(mouse):
    out=np.zeros(n);ts=np.arange(3600)/R
    f0=rng.uniform(2500,4900) if mouse else rng.uniform(510,1430)
    starts=np.arange(2.48*R,n-.25*R,R*(.344 if mouse else .144))
    for start in starts:
        a=int(start+R*rng.uniform(-.022,.022))
        for delta,wt in [(0,1),(rng.integers(1500,4100),.56)]:
            b=a+int(delta)
            center=f0*rng.uniform(.85,1.18)
            noise=rng.normal(size=len(ts))
            if mouse:noise=np.diff(noise,prepend=0)
            # Unseen chirped contact resonance, two echoes and a separately filtered impact.
            u=np.cos(2*np.pi*center*(ts+1.8*ts**2))+.5*np.sin(2*np.pi*center*1.87*ts)+.54*noise
            u*=np.exp(-ts/(.002 if mouse else [.004,.009,.013][j%3]))
            u[31:]+=.25*u[:-31];u[173:]-=.14*u[:-173]
            if j%4!=0:u=sosfilt(butter(3,[16000,6700,9500,13700][j%4],fs=R,output='sos'),u)
            out[b:b+len(u)]+=wt*u*rng.uniform(.058,.185)/np.max(abs(u))
    return out
 return x,fan,events(False),events(True)
def render(exe,sr,inputs):
 src=b''.join(struct.pack('<II',len(x),int(train))+x.astype('<f4').tobytes() for x,train in inputs)
 raw=subprocess.check_output([str(exe),str(sr),str(len(inputs))],input=src)
 a=np.frombuffer(raw,'<f4').reshape(len(inputs),-1)
 assert np.isfinite(a).all() and a.shape[1]==len(inputs[0][0])
 return a.astype(float)
def energy(z):return np.sum(z*z,dtype=float)+1e-24
def db(a,b):return 10*np.log10(energy(a)/energy(b))
def compare(old,new):
 print('VST3 processor defaults, Monitor, mono, 64 frames, latency compensated 127 samples')
 print('columns in dB: overlap error reduction | whole | keyboard | mouse | clean signal/error | clean power change')
 saved=[]
 for j in range(12):
    x,fan,k,m=scene(j);saved.append((x,fan,k,m))
 for sr,rows in [(48000,saved),(44100,saved[:3]),(96000,saved[:1])]:
    print('sample rate',sr)
    stats=[]
    for j,signals in enumerate(rows):
        x,fan,k,m=[resample_poly(a,sr,R) if sr!=R else a for a in signals]
        active=np.arange(len(x))>=int(2.3*sr)
        def mask(x,th):
            hop=sr//100
            return np.repeat(np.mean(np.pad(x,(0,(-len(x))%hop)).reshape(-1,hop)**2,axis=1)>th**2,hop)[:len(x)]
        overlap=mask(x,.012)&mask(k+m,.006)
        assert overlap.sum()>0
        inputs=[(x+fan+k+m,True),(x+k,False),(x+m,False),(x,False)]
        pair=[]
        for title,exe in [('0.14',old),('0.18',new)]:
            y=render(exe,sr,inputs)
            def reduced(i,scope):return db((inputs[i][0]-x)[scope],(y[i]-x)[scope])
            vals=[reduced(0,overlap),reduced(0,active),reduced(1,active),reduced(2,active),db(x,y[3]-x),db(y[3],x)]
            print(j,title,*np.round(vals,3),flush=True);pair.append(vals)
        stats.append(pair)
    a=np.array(stats)
    print('Means only over these simulated examples, 0.14 then 0.18',np.round(a.mean(axis=0),4))
    print('Overlap wins',int(sum(a[:,1,0]>a[:,0,0])),'of',len(rows),'delta',np.round((a[:,1]-a[:,0]).mean(axis=0),4),flush=True)
    if sr==96000:assert np.array_equal(a[:,0],a[:,1])
 # Fixed shared Korean example and reproducible listening comparison.
 def get(label):
    rate,z=wavfile.read(root/'Samples'/label);assert rate==R
    return z.astype(float)/32768
 mix=get('Desk.wav');ref=get('Desk-Clean.wav');i=round(2.3*R)
 v=[mix]+[render(exe,R,[(mix,True)])[0] for exe in (old,new)]
 print('Desk, default Discord 0.14 and 0.18 (2.3 s to end), dB',*[round(db((mix-ref)[i:],(b-ref)[i:]),4) for b in v[1:]])
 out=[]
 for name,z in zip(['Input','0.14','0.18'],v):
    if out:out.append(np.zeros(round(.4*R)))
    print(name,'starts at',sum(map(len,out))/R)
    out.append(z[i:])
 wav=np.concatenate(out);assert max(abs(wav))<.99
 wavfile.write(root/'Samples'/'Prism-0.18-Discord-ABC-KO.wav',R,np.rint(wav*32768).astype('<i2'))
if __name__=='__main__':compare(*[Path(p).resolve() for p in sys.argv[1:3]])
