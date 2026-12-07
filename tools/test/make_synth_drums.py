# Genera una bateria sintetica (100 BPM, groove de 2 compases + remates de toms cada 4 ciclos) para probar el analizador TABBIE.
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, lfilter
sr=44100; bpm=100.0; step=60/bpm/4; rng=np.random.default_rng(7)
env=lambda n,tau: np.exp(-(np.arange(n)/sr)/tau)
def kick(v):
    n=int(.35*sr); t=np.arange(n)/sr; f=50+90*np.exp(-t/0.02); x=np.sin(2*np.pi*np.cumsum(f)/sr)*env(n,.11); x[:60]+=np.hanning(120)[:60]*0.3; return x*v
def snare(v):
    n=int(.35*sr); b,a=butter(2,1500/(sr/2),'high'); nz=lfilter(b,a,rng.standard_normal(n))*env(n,.07); t=np.arange(n)/sr
    return (nz*0.7+np.sin(2*np.pi*190*t)*env(n,.05)*0.5)*v
def hat(v,o=False):
    n=int((.5 if o else .12)*sr); b,a=butter(2,7000/(sr/2),'high'); return lfilter(b,a,rng.standard_normal(n))*env(n,.18 if o else .02)*v*0.45
def tom(v,f0=150):
    n=int(.4*sr); t=np.arange(n)/sr; return np.sin(2*np.pi*np.cumsum(f0*(1+.3*np.exp(-t/.03)))/sr)*env(n,.12)*v
bars=32; total=int((bars*16*step+2)*sr); y=np.zeros(total)
def put(x,t):
    i=int(t*sr)
    if i>=0: y[i:i+len(x)]+=x[:max(0,total-i)]
for b in range(bars):
    fillwin=(b%2==1) and ((b//2)%4==3)
    for s in range(16):
        t=(b*16+s)*step+rng.normal(0,0.004); vv=lambda base: float(np.clip(base+rng.normal(0,0.06),0.2,1))
        if fillwin and s>=8: put((snare if s%2==0 else (lambda v: tom(v,150-3*(s-8))))(vv(0.5+0.06*(s-8))),t); continue
        if s in (0,6,8,10): put(kick(vv(.85)),t)
        if s in (4,12): put(snare(vv(.8)),t)
        if s%2==0: put(hat(vv(.7 if s%4==0 else .5)),t)
        if s==14 and b%2==1: put(hat(vv(.8),True),t)
y/=np.max(np.abs(y))*1.05
wavfile.write('synth_drums.wav',sr,np.stack([y,y*0.98],axis=1).astype(np.float32))
