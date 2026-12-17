"""Standalone Windows x64 bundle via pip install ziglang==0.14.1."""
import sys,subprocess,pathlib,os,hashlib
os.chdir(pathlib.Path(__file__).resolve().parent)
dst=pathlib.Path('out/NectraPrism.vst3/Contents/x86_64-win/NectraPrism.vst3')
dst.parent.mkdir(exist_ok=True,parents=True)
subprocess.run([sys.executable,'-m','ziglang','c++','-target','x86_64-windows-gnu','-O3','-DNDEBUG','-std=c++17','-Ivendor','-shared','-s','Plugin.cpp','-o','NectraPrism.dll','-luser32','-lgdi32','-lcomdlg32'],check=True)
dst.write_bytes(pathlib.Path('NectraPrism.dll').read_bytes())
print(hashlib.sha256(dst.read_bytes()).hexdigest(),dst)
subprocess.run([sys.executable,'-m','ziglang','c++','-target','x86_64-windows-gnu','-O2','-std=c++17','-Ivendor','-s','Verify.cpp','-o','../PrismCheck.exe','-luser32'],check=True)
