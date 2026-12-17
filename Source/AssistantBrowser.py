from playwright.sync_api import sync_playwright
from pathlib import Path
import numpy as np,sys,struct
from scipy.io import wavfile
root=Path(__file__).resolve().parent.parent
samples=root/'Samples'
with sync_playwright() as pw:
 browser=pw.chromium.launch(executable_path=str(Path(sys.argv[1]).resolve()),args=['--no-sandbox','--disable-dev-shm-usage','--disable-gpu'])
 t=browser.new_page(viewport={'width':1440,'height':970});errors=[]
 t.on('pageerror',lambda e: (errors.append(str(e)[:140]),print('Browser error',errors[-1])))
 t.on('dialog',lambda d:d.accept())
 t.set_default_timeout(12000)
 t.goto(next(root.glob('*.html')).as_uri())
 def download(sel):
  with t.expect_download() as dl:t.click(sel)
  return dl.value.path()
 def start():
  t.click('#assistantOpen')
  t.wait_for_function('plan && !document.querySelector("#intent").disabled')
  print(t.inner_text('#scanInfo'),t.inner_text('#planTime'),t.inner_text('#planList').replace('\n',' '))
 def preset(dst):
  q=download('#savePlan').read_bytes()
  a=struct.unpack('<II28dII',q)
  assert a[:2]==(0x51545034,13) and a[-2]==t.evaluate('plan.route')
  assert np.allclose(a[2:30],t.evaluate('Array.from(plan.k)'))
  (samples/dst).write_bytes(q)
 start()
 if len(sys.argv)>2:t.screenshot(path=sys.argv[2]+'/assist.png')
 assert t.evaluate('plan.k[20]>.7 && plan.k[3]>0 && !plan.route && !plan.k[26]')
 t.select_option('#power',index=0);small=t.evaluate('plan.k[20]')
 t.select_option('#power',index=2);assert t.evaluate('plan.k[20]')>small
 t.select_option('#power',index=1)
 old=t.evaluate('Array.from(currentKnobs())')
 for btn in ['#hearA','#hearB']:
  t.click(btn);t.wait_for_function('clipSource!==null')
  print(btn,t.inner_text('#heard'))
  if btn=='#hearB':t.evaluate('window.auditioned=clipSource.buffer.getChannelData(0).slice()')
  t.click('#hearStop')
 assert t.evaluate('undo.length===0 && data[0].every((v,i)=>v===orig[0][i])')
 k=t.evaluate('Array.from(plan.k)')
 preset('Assist-Discord.qtp')
 t.click('#usePlan');assert np.allclose(k,t.evaluate('Array.from(currentKnobs())'))
 assert t.evaluate('undo.length===0 && data[0].every((v,i)=>v===orig[0][i])')
 t.click('#undoPlan');assert old==t.evaluate('Array.from(currentKnobs())')
 start();t.click('#usePlan');t.select_option('#format','4')
 t.click('#run');t.wait_for_function('!busy&&undo.length===1')
 delta=t.evaluate('auditioned.reduce((m,v,i)=>Math.max(m,Math.abs(v-data[0][i+110400])),0)')
 print('Desk preview vs rendered output max deviation',delta);assert delta<1e-6
 sr,y=wavfile.read(download('#save'))
 def read(n):
  rate,v=wavfile.read(samples/(n+'.wav'));assert rate==sr==48000
  return v.astype('f')/32768
 x,ref=read('Desk'),read('Desk-Clean')
 assert np.isfinite(y).all() and y.shape==x.shape and y.dtype==np.float32
 i=round(2.3*sr);x=x[i:];y=y[i:];ref=ref[i:]
 e=lambda a:np.sum((a-ref)**2,dtype=np.float64)
 print('Desk error reduction vs clean, from 2.3 s to end, dB',10*np.log10(e(x)/e(y)))
 print('First and second excerpt, s',len(x)/sr,len(y)/sr,'second begins at',len(x)/sr+.4,'peak',max(abs(x).max(),abs(y).max()))
 ab=np.concatenate([x,np.zeros(round(.4*sr)),y]);assert abs(ab).max()<1
 wavfile.write(samples/'Nectra-Prism-0.21-AB-KO.wav',sr,np.rint(ab*32768).astype('<i2'))
 t.click('#undo');t.click('#demo');start()
 t.select_option('#intent',index=3);print(t.inner_text('#measurements').replace('\n',' '))
 assert '60 Hz' in t.inner_text('#measurements') and t.evaluate('plan.k[4]&&plan.k[9]&&plan.serial[0]===1&&plan.serial[1]===3')
 preset('Assist-Archive.qtp')
 t.select_option('#intent',index=2);assert t.evaluate('!plan.route && [6,7,14,17,20,21,27].every(i=>plan.k[i]===0)')
 t.click('#dismissAssist');t.click('#voiceDemo');start()
 assert t.evaluate('plan.k[27] && plan.serial.includes(4)')
 t.click('#hearB');t.wait_for_function('clipSource!==null');t.click('#hearStop')
 t.evaluate('a=0;b=.2');t.select_option('#scanArea',index=1)
 t.wait_for_function('plan && document.querySelector("#usePlan").disabled')
 t.click('#dismissAssist')
 t.evaluate("load([new Float32Array(48000)],48000,'silent.wav')")
 start();assert t.is_disabled('#usePlan') and t.is_disabled('#savePlan')
 t.click('#dismissAssist')
 for n in ['Desk-Clean.wav','Room-Clean.wav']:
  t.set_input_files('#file',str(samples/n))
  t.wait_for_function('(n)=>name.includes(n)',arg=n)
  start();t.select_option('#intent',index=0)
  assert t.is_disabled('#usePlan') and t.is_disabled('#savePlan')
  print(n,'Discord no change')
  t.click('#dismissAssist')
 assert not errors,errors
 print('PASS preview, no mutation, strength, QTP roundtrip values, settings undo, WAV export, serial, guitar guard, short selection and silence')
 browser.close()
