from pathlib import Path
from scipy.io import wavfile
from pedalboard import load_plugin
import numpy as np,sys
f=str(Path(sys.argv[1]).resolve())
p=load_plugin(f)
rate,a=wavfile.read(Path(__file__).resolve().parent.parent/'Samples/Desk.wav')
x=a.astype('f')/32768
print(p.name,len(p.parameters),p.parameters['quality'].valid_values)
assert p.name=='Nectra Prism' and len(p.parameters)==32
for m in ['Monitor','Balanced','HQ','Ultra']:
 p.quality=m;p.neural_voice=m!="Balanced"
 p.keyboard=61;p.speech_focus=21;p.de_click=25
 for src in [x,np.stack([x,-x])]:
  y=p.process(src,rate,buffer_size=64)
  z=p.process(src,rate,buffer_size=256)
  assert y.shape==src.shape and np.isfinite(y).all()
  assert np.max(abs(y-src))>.001 and np.max(abs(y-z))<1e-5
  if y.ndim==2:assert np.max(abs(y[0]+y[1]))<1e-6
  print(m,y.shape,'block difference',np.max(abs(y-z)),'RMS change',np.mean((y-src)**2)**.5)
 q=load_plugin(f);q.raw_state=p.raw_state
 assert q.quality==m and bool(q.neural_voice)==(m!="Balanced") and abs(q.keyboard-61)<.01
 print('Reloaded quality and keyboard setting',q.quality,q.keyboard)
print('PASS')
