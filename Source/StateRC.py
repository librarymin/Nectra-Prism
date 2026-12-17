"""Cross-version state transfer in independent processes."""
import numpy as np,sys,subprocess
from pathlib import Path
from tempfile import TemporaryDirectory
from scipy.io import wavfile
from pedalboard import load_plugin
if len(sys.argv)==3:
 with TemporaryDirectory() as td:
  for i,path in enumerate(sys.argv[1:]):
   subprocess.run([sys.executable,__file__,path,td,str(i)],check=True)
 print('PASS')
else:
 _,src,td,version=sys.argv
 sr,x=wavfile.read(Path(__file__).resolve().parents[1]/'Samples/Desk.wav')
 x=x.astype('f')/32768
 for mode in ['Monitor','Balanced','HQ','Ultra']:
  path=Path(td)/mode
  p=load_plugin(str(Path(src).resolve()))
  assert len(p.parameters)==32
  if version=='0':
   p.quality=mode;p.keyboard=77;p.mouse=68;p.neural_voice=True;p.adaptive=False
   p.speech_focus=29;p.de_reverb=14
   path.write_bytes(p.raw_state)
  else:p.raw_state=path.read_bytes()
  assert p.quality==mode and p.neural_voice and p.keyboard==77 and p.mouse==68 and p.speech_focus==29 and p.de_reverb==14
  y=p.process(x,sr,buffer_size=64)
  assert np.isfinite(y).all()
  if version=='0':np.save(path,y)
  else:
   prev=np.load(path.with_suffix('.npy'))
   print(mode,'0.21 raw_state -> 1.0 RC1, peak difference',abs(y-prev).max())
   assert np.array_equal(prev,y)
   a=load_plugin(str(Path(src).resolve()))
   a.quality=mode;a.keyboard=77;a.mouse=68;a.neural_voice=True;a.adaptive=False
   a.speech_focus=29;a.de_reverb=14
   assert np.array_equal(a.process(x,sr,buffer_size=64),y)
