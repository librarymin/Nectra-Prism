"""Offline Korean speech synthesis for synthetic training and test fixtures only."""
import ctypes as ct
import numpy as np
from scipy.signal import resample_poly
from pathlib import Path
import espeakng_loader as lib
engine=lib.load_library()
rate=engine.espeak_Initialize(2,0,str(Path(lib.get_data_path()).parent).encode(),0)
if rate<=0:raise RuntimeError('eSpeak NG initialization failed')
pieces=[]
@ct.CFUNCTYPE(ct.c_int,ct.POINTER(ct.c_short),ct.c_int,ct.c_void_p)
def sink(ptr,n,events):
 if ptr and n>0:pieces.append(ct.string_at(ptr,n*2))
 return 0
engine.espeak_SetSynthCallback(sink)
def speak(text,voice='ko',speed=155,pitch=50):
 pieces.clear()
 if engine.espeak_SetVoiceByName(voice.encode()):raise ValueError(voice)
 engine.espeak_SetParameter(1,speed,0)
 engine.espeak_SetParameter(3,pitch,0)
 b=text.encode('utf8')
 err=engine.espeak_Synth(b,ct.c_size_t(len(b)+1),0,1,0,1,None,None)
 if err or not pieces:raise ValueError('Korean synthesis failed')
 x=np.frombuffer(b''.join(pieces),dtype='<i2').astype('f')/32768
 return resample_poly(x,48000,rate)
