"""Smoke test the non-destructive preview with the embedded speech example."""
from pathlib import Path
from playwright.sync_api import sync_playwright
import sys
with sync_playwright() as pw:
 b=pw.chromium.launch(executable_path=str(Path(sys.argv[1]).resolve()),args=['--no-sandbox','--disable-gpu'])
 t=b.new_page(viewport={'width':1440,'height':960});errors=[]
 t.set_default_timeout(15000)
 t.on('pageerror',lambda e:errors.append(str(e)[:300]))
 t.goto(next(Path(__file__).resolve().parents[1].glob('*.html')).as_uri())
 t.wait_for_function("typeof dsp!=='undefined' && data[0].length>1000")
 t.wait_for_timeout(300)
 if len(sys.argv)>2:t.screenshot(path=sys.argv[2])
 for width in [1440,1280,1024,960,768,412,375,320]:
  t.set_viewport_size({'width':width,'height':900});t.wait_for_timeout(90)
  scroll=t.evaluate('document.documentElement.scrollWidth')
  print('Viewport',width,'scroll width',scroll)
  assert scroll<=width+1
 t.set_viewport_size({'width':1366,'height':768})
 for selected in [False,True]:
  if selected:t.select_option('#range','selection')
  t.click('#previewAuto')
  t.wait_for_function('src!==null && document.body.classList.contains("previewing")')
  assert t.evaluate('!busy&&!undo.length&&!redo.length&&data[0].every((x,i)=>x===orig[0][i])')
  assert t.evaluate('playEnd-playAt<=10 && pair[1].source.buffer.getChannelData(0).some((v,i)=>Math.abs(v-pair[0].source.buffer.getChannelData(0)[i])>1e-6)')
  for k,v in zip('adb',('dry','diff','wet')):
   t.keyboard.press(k)
   assert t.evaluate("document.querySelector('#listen').value")==v
  t.click('#previewAuto')
  assert t.evaluate('src===null&&!undo.length')
  print('Preview, A/B/D, stop and source integrity PASS',selected)
 t.click('#run');t.wait_for_function('!busy&&undo.length===1')
 t.click('#undo')
 assert t.evaluate('data[0].every((v,i)=>v===orig[0][i])')
 assert not errors,errors
 print('Commit and undo PASS')
 b.close()
