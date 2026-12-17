from pathlib import Path
import subprocess,sys,hashlib
here=Path(__file__).resolve().parent
def digest(name):return hashlib.sha256((here.parent/name).read_bytes()).hexdigest()
base=digest('Diagnostics/Prism0210.dll')
current=digest('NectraPrism.vst3/Contents/x86_64-win/NectraPrism.vst3')
(here/'KitHashes.h').write_text(f'#pragma once\n#define PRISM_BASE_SHA "{base}"\n#define PRISM_CURRENT_SHA "{current}"\n')
subprocess.run([sys.executable,'-m','ziglang','c++','-target','x86_64-windows-gnu','-std=c++17','-O2','-Ivendor','-s','PrismTest.cpp','-o','../PrismTest.exe','-luser32','-lgdi32','-lpsapi','-lbcrypt'],cwd=here,check=True)
