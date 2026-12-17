"""Compare two builds of OverlapHost via latency-compensated 64-frame plugin calls."""
from DeskScenes21 import *
import sys,struct
def render(path,rate,x,learn=False):
 blob=struct.pack('<II',len(x),learn)+x.astype('<f4').tobytes()
 y=np.frombuffer(sp.check_output([path,str(rate),'1'],input=blob),'<f4').astype(float)
 assert len(y)==len(x) and np.isfinite(y).all()
 return y
def db(x,y):return 10*np.log10((x@x+1e-20)/(y@y+1e-20))
def active(x,f,r):
 n=r//100
 return np.repeat((np.pad(x,(0,-len(x)%n)).reshape(-1,n)**2).mean(axis=1)>f*f,n)[:len(x)]
def bench(hosts,n=16,seed=8970):
 sr,x=wavfile.read(samples/'Desk-Clean.wav');x=x.astype(float)/32768
 _,source=wavfile.read(samples/'Desk.wav');source=source.astype(float)/32768
 assert sr==R
 for learn in [False,True]:
    print('Desk.wav error reduction dB, learned',learn,*[round(db((source-x)[110400:],(render(h,R,source,learn)-x)[110400:]),4) for h in hosts])
 v=[speech('rms',t) for t in ['There is a large building across the street.','Could you open the window before we sit down?','He pointed at the numbers on the clock.','Just a second while I put these files away.']]
 rows=[]
 for j in range(n):
    r=np.random.default_rng(seed+j);rate=[48000,48000,44100,44100][j//4%4]
    u=v[(j+j//4)%4] if (j//4)%2 else x[110400:303000]
    u=np.pad(u*r.uniform(.13,.39)/max(abs(u)),(5400,9000))
    clean,fan,z=scene(r,u,j%4,rate,True)
    mix=clean+fan+z;mask=active(clean,.010,rate)&active(z,.004,rate)
    assert mask.any()
    row=[]
    for h in hosts:
        y=render(h,rate,mix);c=render(h,rate,clean)
        row.append([db((mix-clean)[mask],(y-clean)[mask]),db(mix-clean,y-clean),db(clean,c-clean)])
    print(j,rate,['key','mouse','wheel','rapid'][j%4],*np.round(np.ravel(row),3),flush=True)
    rows.append(row)
 rows=np.array(rows)
 print('Means per version in dB: overlap error reduction / full error reduction / clean SDR')
 print(np.round(rows.mean(axis=0),4))
 print('Improved vs first', (rows>rows[:,0:1]).sum(axis=0))
 for i in range(4):print(['key','mouse','wheel','rapid'][i],np.round(rows[i::4,:,0].mean(axis=0),3))
if __name__=='__main__':bench(sys.argv[1:])
