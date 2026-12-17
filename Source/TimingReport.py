from pathlib import Path
import csv,statistics as st
rows=list(csv.DictReader((Path(__file__).resolve().parents[1]/'Tests'/'Timing020.csv').open()))
print('block mode tap version calls wall50 wall99 wall999 wallMax wallLate cpu50 cpu99 cpuMax cpuLate learnCpu50')
for b,m,t in dict.fromkeys((r['block'],r['quality'],r['tap']) for r in rows):
 group=[r for r in rows if (r['block'],r['quality'],r['tap'])==(b,m,t)]
 assert len(set(r['hash'] for r in group))==1
 for v in ['019','020','portable']:
  data=[r for r in group if r['version']==v]
  values=[]
  for k in 'calls wall50 wall99 wall999 wallMax wallLate cpu50 cpu99 cpuMax cpuLate learnCpu50'.split():
   if k=='calls' or k.endswith('Late'):values.append(sum(int(r[k]) for r in data))
   else:values.append(format((max if k.endswith('Max') else st.median)(float(r[k]) for r in data),'.3f'))
  print(b,m,t,v,*values)
print('Microseconds. Medians of per-run percentiles, maximum of maxima, sum of counts.')
print('Mode 0 Monitor, 3 Ultra. Tap 1 writes the spectrum ring. UI drawing excluded.')
print('Portable = 0.20 with AVX disabled. All versions in each group had matching output hashes.')
