"""Build a local single-file editor using Python and ziglang 0.14.1."""
import sys,base64,os,subprocess
from pathlib import Path
os.chdir(Path(__file__).resolve().parent)
subprocess.run([sys.executable,'-m','ziglang','c++','-std=c++17','-target','wasm32-wasi','-mexec-model=reactor','-O3','-fno-exceptions','-fno-rtti','-DNDEBUG','-Wl,--strip-all','Bridge.cpp','-o','engine.wasm'],check=True)
s=Path('Studio.template.html').read_text(encoding='utf-8')
for token,path in [('WASM64','engine.wasm'),('DEMO64','../Samples/Demo.wav'),('KEYWAV','../Samples/Desk.wav'),('INTERFERENCE64','../Samples/Interference.wav'),('ROOMWAV','../Samples/Room-Mix.wav')]:
 s=s.replace(token,base64.b64encode(Path(path).read_bytes()).decode())
Path('../Nectra-Prism-Editor-1.0.0-RC1-KO.html').write_bytes(s.encode('utf-8'))
