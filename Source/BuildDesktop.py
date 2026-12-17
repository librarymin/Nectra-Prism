"""Build the Windows x64 editor. Run in a working copy with ziglang 0.14.1."""
import sys,subprocess,os,hashlib
from pathlib import Path
os.chdir(Path(__file__).resolve().parent)
z=[sys.executable,'-m','ziglang']
out=Path('../PrismEditor.exe')
subprocess.run(z+['rc','/fo','Desktop.res','Desktop.rc'],check=True)
subprocess.run(z+['c++','-target','x86_64-windows-gnu','-std=c++17','-O3','-DNDEBUG','-s','-Wl,--subsystem,windows','Desktop.cpp','Desktop.res','-o',str(out),'-luser32','-lgdi32','-lshell32','-lcomdlg32','-lwinmm'],check=True)
print(out, out.stat().st_size,hashlib.sha256(out.read_bytes()).hexdigest())
