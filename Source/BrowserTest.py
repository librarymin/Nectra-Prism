from playwright.sync_api import sync_playwright
from pathlib import Path
import numpy as np,sys,struct
from scipy.io import wavfile
root=Path(__file__).resolve().parent.parent
samples=root/'Samples'
with sync_playwright() as pw:
 browser=pw.chromium.launch(executable_path=str(Path(sys.argv[1]).resolve()),args=['--no-sandbox','--disable-dev-shm-usage','--disable-gpu'])
 t=browser.new_page(viewport={'width':1440,'height':1020});errors=[]
 t.on('pageerror',lambda e:errors.append(str(e)[:140]));t.on('dialog',lambda d:d.accept())
 t.set_default_timeout(14000)
 t.goto(next(root.glob('*.html')).as_uri());t.wait_for_timeout(400)
 print('start',errors,t.inner_text('#status'))
 if len(sys.argv)>2:t.screenshot(path=sys.argv[2]+'/spec.png',full_page=True)
 def download(sel):
  with t.expect_download() as dl:t.click(sel)
  return dl.value.path()
 def export():return wavfile.read(download('#save'))[1]
 def run():t.click('#run');t.wait_for_function('!busy && undo.length===1')
 def undo():t.click('#undo');assert t.evaluate('!undo.length&&data[0].every((v,i)=>v===orig[0][i])')
 t.click('#specDemo');t.select_option('#format','4');t.click('#previewRepair');t.wait_for_function('src!==null')
 assert t.evaluate('undo.length===0&&data[0].every((v,i)=>v===orig[0][i])')
 t.evaluate('stop()')
 sr,x=wavfile.read(samples/'Room-Clean.wav');x=x.astype('f')/32768
 _,y=wavfile.read(samples/'Interference.wav');y=y.astype('f')/32768
 for mode in ['smart','phase','time','cut','freq','copy']:
  t.select_option('#mode',mode);t.click('#apply');t.wait_for_function('!busy&&undo.length===1')
  z=export();assert np.isfinite(z).all() and len(z)==len(y)
  assert np.array_equal(z[:86880],y[:86880]) and np.array_equal(z[103200:],y[103200:])
  diff=10*np.log10(np.sum((y-x)**2)/np.sum((z-x)**2));print(mode,'whole-clip error reduction (dB)',round(float(diff),3))
  if mode=='smart':
   assert diff>6
   wavfile.write(samples/'Interference-Fixed.wav',sr,(z*32768).round().clip(-32768,32767).astype('<i2'))
  undo()
 t.click('#redo');assert t.evaluate('undo.length===1')
 undo();print('Preview, exact time bounds and undo/redo pass')
 t.click('#deskDemo')
 t.click('#rack summary');t.click('#serial')
 print('Five slots',t.inner_text('#lag'));assert t.evaluate('bits()===0x154321')
 t.click('#empty')
 for j in [2,4]:
  t.select_option('#moduleSelect',str(j));t.click('#addModule')
 assert t.evaluate('bits()===0x100042')
 t.click('#sourceFx');t.locator('#q14').fill('75');t.select_option('#model','1')
 assert t.get_attribute('#lag','title')=='254 samples'
 if len(sys.argv)>2:t.screenshot(path=sys.argv[2]+'/chain.png',full_page=True)
 run();ab=export();undo()
 row=t.locator('.slot').first
 row.locator('button').nth(2).click();assert t.evaluate('bits()===0x100024')
 run();ba=export();undo()
 diff=np.max(abs(ab-ba));print('Reordered output changes by',diff)
 assert diff>.0001
 row.locator('button').first.click();assert t.evaluate('bits()===0x10002c')
 assert t.get_attribute('#lag','title')=='254 samples'
 row.locator('button').first.click()
 t.click('#opts summary')
 raw=download('#exportQtp').read_bytes()
 assert len(raw)==240 and struct.unpack_from('<I',raw,232)[0]==0x100024
 (samples/'Voice-Desk-Serial.qtp').write_bytes(raw)
 if len(sys.argv)>3:
  import subprocess
  _,v=wavfile.read(samples/'Desk.wav')
  y=np.frombuffer(subprocess.check_output([sys.argv[3],str(samples/'Voice-Desk-Serial.qtp'),str(len(v))],input=(v.astype('f')/32768).tobytes()),'<f')
  print('Native 64-sample vs browser 4096-sample chain max deviation',abs(y-ba).max())
  assert np.max(abs(y-ba))<.00001
 t.click('#empty');assert t.get_attribute('#lag','title')=='0 samples'
 t.set_input_files('#qtp',str(samples/'Voice-Desk-Serial.qtp'));t.wait_for_function('bits()===0x100024')
 run();assert np.max(abs(export()-ba))<1e-6;undo()
 row.locator('button').last.click();assert t.get_attribute('#lag','title')=='127 samples'
 t.set_input_files('#qtp',str(samples/'Voice-HQ.qtp'));t.wait_for_function('bits()===0')
 assert t.get_attribute('#lag','title')=='1278 samples'
 print('Add/remove/bypass/move, preset transfer, delay, legacy import pass')
 t.click('#voiceDemo');run();assert t.is_visible('#altBtn')
 print('Neural and Classic audition track present. Errors',errors);assert not errors
 browser.close()
