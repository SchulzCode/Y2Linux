import os, sys, numpy as np
FS=48000
x=np.load(sys.argv[1] if len(sys.argv)>1 else 'rec/clicks.npy')
# find the actual sample rate used by the Recorder
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gslive import FS
f0=1000.0
t=np.arange(len(x))/FS
z=x*np.exp(-2j*np.pi*f0*t)
k=int(FS*0.0010)  # 1 ms boxcar
c=np.cumsum(np.concatenate([[0],z]))
env=np.abs((c[k:]-c[:-k])/k)*2
# segment: tone present where smoothed env > 0.3*max
sm=np.convolve(env,np.ones(int(FS*0.2))/int(FS*0.2),'same')
on=sm>0.5*np.max(sm)
edges=np.flatnonzero(np.diff(on.astype(int)))
print("segments:",[(round(edges[i]/FS,1),round(edges[i+1]/FS,1)) for i in range(0,len(edges)-1,2)])
for i in range(0,len(edges)-1,2):
    a,b=edges[i]+int(FS*0.5),edges[i+1]-int(FS*0.5)
    seg=env[a:b]; med=np.median(seg)
    low=seg<0.5*med
    ev=np.flatnonzero(low&~np.concatenate([[False],low[:-1]]))
    print(f"{a/FS:7.1f}-{b/FS:7.1f} s  med={med:.3f}  dips<50%: {len(ev)}  dips<80%:",int(np.sum((seg<0.8*med)&~np.concatenate([[False],(seg<0.8*med)[:-1]]))))
print("detail")
for i in range(0,len(edges)-1,2):
    a,b=edges[i]+int(FS*0.5),edges[i+1]-int(FS*0.5)
    seg=env[a:b]; med=np.median(seg); low=seg<0.5*med
    st=np.flatnonzero(low&~np.concatenate([[False],low[:-1]])); en=np.flatnonzero(low&~np.concatenate([low[1:],[False]]))
    print([(round(s/FS,3), round((e-s+1)/FS*1000,1), round(float(seg[s:e+1].min()/med),2)) for s,e in zip(st,en)])
