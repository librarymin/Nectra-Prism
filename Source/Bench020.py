"""Run the same performance probe against two Source trees, in ABBA order.
Example: python3 Bench020.py ../../p19/Source 2 >../Tests/Timing020.csv
Linux only. The process runs without a DAW or audio hardware."""
from pathlib import Path
import os,subprocess as sp,sys,tempfile
root=Path(__file__).resolve().parent
prior=Path(sys.argv[1]).resolve()
cpu=int(sys.argv[2]) if len(sys.argv)>2 else min(os.sched_getaffinity(0))
fixture=root.parent/'Samples/Desk.wav'
print('version,block,quality,tap,delay,calls,wall50,wall99,wall999,wallMax,wallLate,cpu50,cpu99,cpuMax,cpuLate,maxCpuOfWallLate,learnCpu50,hash',flush=True)
with tempfile.TemporaryDirectory() as td:
 if len(sys.argv)==6:
  exes=dict(zip(['019','020','portable'],sys.argv[3:]))
 else:
  exes={k:Path(td)/k for k in ['019','020','portable']}
  for name,exe in exes.items():
   src=prior if name=='019' else root
   flags=['-DPRISM_PORTABLE'] if name=='portable' else []
   sp.run(['g++','-O3','-std=c++17','-I'+str(src),'-I'+str(src/'vendor'),*flags,str(root/'RealtimeBench.cpp'),'-o',exe],check=True)
 os.sched_setaffinity(0,{cpu})
 for block,mode,tap,reps,cycles in [(64,0,0,4,2),(64,0,1,2,1),(32,0,0,2,1),(128,0,0,2,1),(64,3,0,2,1),(8,0,0,1,1)]:
  prev=None
  for name in ['019','020','020','019']*cycles+['portable']:
   row=sp.check_output([exes[name],fixture,str(block),str(mode),str(tap),str(reps)],text=True).strip()
   digest=row.split(',')[-1]
   assert prev in (None,digest),(block,mode,tap,name)
   prev=digest
   print(name+','+row,flush=True)
