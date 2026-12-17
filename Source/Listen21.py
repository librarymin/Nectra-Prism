"""One level-matched-by-input comparison. No peak or loudness normalization."""
from Benchmark21 import *
sr,x=wavfile.read(samples/'Desk.wav');assert sr==48000
x=x.astype(float)/32768
parts=[x]+[render(h,sr,x,True) for h in sys.argv[1:3]]
assert len(parts)==3
gap=np.zeros(19200);y=np.concatenate([np.r_[a[110400:],gap] for a in parts])[:-len(gap)]
assert max(abs(y))<.99
wavfile.write(samples/'Prism-0.21-Discord-ABC-KO.wav',sr,np.rint(y*32768).astype('<i2'))
for i,name in enumerate(['input','0.20.1','0.21.0']):print(name,'start seconds',i*((len(x)-110400)/sr+.4))
