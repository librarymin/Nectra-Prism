"""Assemble a 60-second mono test from Prism's existing non-musical speech fixtures."""
import wave
from pathlib import Path
folder=Path(__file__).resolve().parents[1]/'Samples'
def read(name):
 with wave.open(str(folder/name),'rb') as f:
  assert (f.getnchannels(),f.getframerate(),f.getsampwidth(),f.getnframes())==(1,48000,2,405891)
  return f.readframes(f.getnframes())
desk=read('Desk.wav')
clean=read('Desk-Clean.wav')
second=48000*2
track=desk[:2*second]*2
for chunk in [desk,clean]*3:track+=chunk+bytes(9*second-len(chunk))
track+=bytes(2*second)
assert len(track)==60*second
with wave.open(str(folder/'Prism-DAW-60s.wav'),'wb') as f:
 f.setparams((1,2,48000,0,'NONE','not compressed'))
 f.writeframes(track)
with wave.open(str(folder/'Prism-DAW-60s.wav'),'rb') as f:
 assert f.getnframes()==2880000 and f.readframes(2880000)==track
