"""Run python3 TrainDesk21.py ./fit after compiling FitFeatures.cpp with g++ -O3 -std=c++17.
The exporter calls the frozen estimators, the final head is skipped during training."""
from DeskScenes21 import *
from sklearn.neural_network import MLPRegressor
from threadpoolctl import threadpool_limits
import sys
def power(x):
 a=np.lib.stride_tricks.sliding_window_view(np.pad(x,(96,0)),128)[::32]
 return abs(np.fft.rfft(a*np.hanning(129)[:-1]))**2
def grouped(a):return np.add.reduceat(a,[0,1,2,3,4,5,6,8,10,13,16,20,25,31,39,50],axis=1)
def train():
 texts=['We will leave the room after the last inspection.','Start the clock when you see the light go on.','I need some time to check the latest schedule.','She was talking to me on the phone this morning.','They found the other small box under the chair.']
 clips=[speech(v,t) for v in ('slt','awb','kal16') for t in texts]
 r=np.random.default_rng(21051);items=[]
 for j in range(164):
    u=clips[r.integers(len(clips))];pos=r.integers(max(1,len(u)-R*2))
    x=u[pos:pos+2*R].copy();x*=r.uniform(.09,.48)/np.max(abs(x))
    if j%8==3:x*=0
    if j%5==0:
        a=r.integers(len(x)-6000)
        x[a:a+6000]+=np.hanning(6000)*np.diff(r.normal(0,.018,6001))
    x,fan,z=scene(r,x,j%4,44100 if j%3==0 else R)
    if j%7==0:z*=0
    if j%5==1:fan*=0
    mix=power(x+fan+z).astype('<f4')
    raw=sp.check_output([sys.argv[1]],input=mix.tobytes())
    obs=np.frombuffer(raw,'<f4').reshape(len(mix),16,16)
    fg=grouped(power(x+fan));bg=grouped(power(z))
    target=bg/(bg+fg+1e-10)
    # Sample active bands more often. Keep clean fricatives and false alarms.
    use=(r.random(target.shape)<(.035+.22*(bg>.00015)+.18*(obs[:,:,1]>.21))) & (fg+bg>1.e-7)
    items.append((obs[use],target[use]))
 X,Y=[np.concatenate(q).astype('f') for q in zip(*items)]
 print('training rows',X.shape,flush=True)
 net=MLPRegressor(hidden_layer_sizes=(8,),batch_size=1024,max_iter=38,learning_rate_init=.004,random_state=2159,early_stopping=True,tol=.00015,n_iter_no_change=5)
 net.fit(X,Y)
 print('epochs',net.n_iter_,'training loss',net.loss_,flush=True)
 with open(Path(__file__).with_name('DeskCalibration.h'),'w') as f:
    print('#pragma once\nnamespace confidence21 {',file=f)
    for name,a in zip(['hidden','bias','output','offset'],[net.coefs_[0],net.intercepts_[0],net.coefs_[1],net.intercepts_[1]]):
        print('inline constexpr float '+name+'[]={',file=f)
        for row in a.reshape(-1,min(a.size,8)):print(','.join('%.9ef'%v for v in row)+',',file=f)
        print('};',file=f)
    print('}',file=f)
if __name__=='__main__':
 with threadpool_limits(limits=1):train()
