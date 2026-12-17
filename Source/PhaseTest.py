"""Verify interpolation of a short dropout in a non-musical calibration signal."""
from pathlib import Path
import sys,numpy as np
from scipy.io import wavfile
from playwright.sync_api import sync_playwright
root=Path(__file__).resolve().parent.parent
with sync_playwright() as pw:
 b=pw.chromium.launch(executable_path=str(Path(sys.argv[1]).absolute()),args=['--no-sandbox','--disable-gpu'])
 t=b.new_page();t.set_default_timeout(10000)
 t.goto(next(root.glob('*.html')).as_uri())
 t.select_option('#format','4')
 for mode in ['time','phase']:
  t.evaluate("""mode=>{
   let v=Float32Array.from({length:48000},(_,j)=>.12*Math.sin(2*Math.PI*997*j/48000))
   let w=v.slice();v.fill(0,19200,21120)
   load([v,w],48000,'Calibration.wav');tab(true);choosePen(false)
   a=.4;b=.44;lo=750;hi=1250;controls();shade()
   $('mode').value=mode;$('channel').value='0';$('fft').value='2048';$('strength').value=100;describe()
  }""",mode)
  t.click('#apply');t.wait_for_function('!busy && undo.length>0')
  with t.expect_download() as dl:t.click('#save')
  sr,out=wavfile.read(dl.value.path())
  assert sr==48000 and out.shape==(48000,2)
  v=out[:,1];expected=.12*np.sin(2*np.pi*997*np.arange(48000)/48000)
  assert np.max(abs(v-expected))<1e-7 and (out[:19200,0]==v[:19200]).all() and (out[21120:,0]==v[21120:]).all()
  snr=10*np.log10(np.sum(v[19200:21120]**2)/np.sum((out[:,0]-v)**2))
  print('40 ms dropout, 997 Hz calibration. Method',mode,'signal to error dB',snr,'right channel and outside samples intact.')
 b.close()
