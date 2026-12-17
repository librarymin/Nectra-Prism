"""Run in separate processes to prevent the host reusing the same VST3 class."""
from pathlib import Path
import sys,subprocess,numpy as np
from scipy.io import wavfile
from tempfile import TemporaryDirectory
if sys.argv[1]=='--dump':
 from pedalboard import load_plugin
 p=load_plugin(str(Path(sys.argv[2]).resolve()))
 rate,x=wavfile.read(Path(__file__).resolve().parents[1]/'Samples/Desk.wav')
 x=x.astype('f')/32768
 assert rate==48000 and len(p.parameters)==32
 out=[]
 for mode in ('Monitor','Balanced','HQ','Ultra'):
  for channels in (1,2):
   p.quality=mode
   out.append(p.process(x if channels==1 else np.stack((x,-x)),rate,buffer_size=64).flatten())
 np.save(sys.argv[3],np.concatenate(out))
else:
 with TemporaryDirectory() as tmp:
  files=[]
  for k in (1,2):
   f=Path(tmp)/(str(k)+'.npy')
   subprocess.run([sys.executable,__file__,'--dump',sys.argv[k],str(f)],check=True)
   files.append(np.load(f))
  a,b=files
  print('Host parity 0.20 vs 0.20.1, Desk.wav, 48000 Hz, block 64, mono/stereo x all 4 modes')
  print(a.size,'samples, max absolute difference',np.max(abs(a-b)))
  assert np.isfinite(a).all() and a.tobytes()==b.tobytes()
  print('PASS bit identical')
