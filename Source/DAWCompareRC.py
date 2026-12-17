"""Compare native host render on the bundled fixed DAW fixture, not microphone recordings."""
import sys,struct,subprocess
from pathlib import Path
import numpy as np
from scipy.io import wavfile
base=Path(__file__).resolve().parent.parent/'Samples'
r,raw=wavfile.read(base/'Prism-DAW-60s.wav'); sr,c=wavfile.read(base/'Desk-Clean.wav');assert r==sr==48000
x=raw.astype(np.float64)/32768;c=c.astype(np.float64)/32768

def db(v):return 10*np.log10(max(1e-24,np.mean(v*v)))
def render(host,learn):
 return np.frombuffer(subprocess.check_output([host,str(r),'1'],input=struct.pack('<II',len(x),learn)+x.astype('<f4').tobytes()),'<f4').astype(np.float64)
def errors(y):
 k=110400
 return np.mean([db(x[t*r+k:t*r+len(c)]-c[k:])-db(y[t*r+k:t*r+len(c)]-c[k:]) for t in (4,22,40)])
def cleanshift(y):
 k=110400
 return np.mean([db(y[t*r+k:t*r+len(c)])-db(c[k:]) for t in (13,31,49)])
a,b,al,bl=render(sys.argv[1],0),render(sys.argv[2],0),render(sys.argv[1],1),render(sys.argv[2],1)
print('48k mono Discord Monitor, 60s fixed synthetic DAW source. No audio device.')
for name,y in [('0.21 unlearned',a),('RC1 unlearned',b),('0.21 manual learn',al),('RC1 manual learn',bl)]:
 print(name,'background reduction 1-4s',db(x[r:4*r])-db(y[r:4*r]),'speech+desk error reduction (mean of three segments)',errors(y),'clean voice RMS change',cleanshift(y))
assert np.array_equal(al,bl), 'Manual calibration output changed'
assert db(a[r:4*r])-db(b[r:4*r])>3
assert errors(b)>=errors(a)-.1 and abs(cleanshift(b))<.15
length=13*r
z=np.concatenate([q[:length] for q in [x,a,b,bl]])
assert np.isfinite(z).all() and abs(z).max()<1
wavfile.write(base/'Prism-RC1-ABCD-KO.wav',r,np.rint(z*32768).astype('<i2'))
print('PASS: manual path identical, useful automatic attenuation, clean voice RMS retained. WAV sections 0/13/26/39s.')
