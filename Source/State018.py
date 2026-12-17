"""Recall a project state written by the prior Linux VST3 in the new processor."""
from pathlib import Path
import sys
import numpy as np
from scipy.io import wavfile
from pedalboard import load_plugin
sr,x=wavfile.read(Path(__file__).resolve().parent.parent/'Samples/Desk.wav')
x=x.astype('f')/32768
old,new=[str(Path(p).resolve()) for p in sys.argv[1:3]]
for mode in ['Monitor','Balanced','HQ','Ultra']:
 a,b,fresh=load_plugin(old),load_plugin(new),load_plugin(new)
 assert list(a.parameters)==list(b.parameters)==list(fresh.parameters) and len(a.parameters)==32
 for unit in [a,fresh]:
    unit.quality=mode;unit.keyboard=77;unit.mouse=68;unit.neural_voice=True
    unit.speech_focus=29;unit.de_reverb=14
 b.raw_state=a.raw_state
 assert b.quality==mode and b.neural_voice and b.keyboard==77 and b.mouse==68 and b.speech_focus==29 and b.de_reverb==14
 oldwet=a.process(x,sr,buffer_size=64);recalled=b.process(x,sr,buffer_size=64)
 direct=fresh.process(x,sr,buffer_size=64)
 assert np.isfinite(recalled).all() and abs(direct-recalled).max()<1.e-6
 # The changed neural desk model intentionally changes sound with desk controls on.
 diff=abs(recalled-oldwet).max();assert diff>.0001
 for unit in [a,b]:unit.keyboard=0;unit.mouse=0
 off=abs(a.process(x,sr,buffer_size=64)-b.process(x,sr,buffer_size=64)).max()
 assert off<1.e-6
 print(mode,'state recall vs fresh 0.18 max diff',abs(direct-recalled).max(),'old vs new desk on',diff,'desk off',off)
print('PASS')
