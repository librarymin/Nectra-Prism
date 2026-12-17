"""Load both independently built VST3s, then transfer host state. Linux Pedalboard."""
import sys,numpy as np
from pathlib import Path
from scipy.io import wavfile
from pedalboard import load_plugin
wav=Path(__file__).resolve().parent.parent/'Samples/Room-Mix.wav'
sr,x=wavfile.read(wav)
x=x.astype('f')/32768
old,new=[str(Path(p).resolve()) for p in sys.argv[1:3]]
for mode in ('Monitor','Balanced','HQ','Ultra'):
 a,b=load_plugin(old),load_plugin(new)
 assert len(a.parameters)==31 and len(b.parameters)==32
 assert not bool(b.neural_voice)
 a.quality=mode;a.speech_focus=75;a.de_reverb=68
 a.keyboard=25;a.mouse=25
 b.neural_voice=True
 b.raw_state=a.raw_state
 assert b.quality==mode and not bool(b.neural_voice) and b.speech_focus==75
 y=a.process(x,sr,buffer_size=64)
 z=b.process(x,sr,buffer_size=64)
 delta=abs(y-z).max()
 print(mode,'old state restored as Classic, maximum difference',delta)
 assert delta<1.e-6
 b.neural_voice=True
 q=b.process(x,sr,buffer_size=64)
 assert np.isfinite(q).all() and abs(q-z).max()>.001
print('PASS')
