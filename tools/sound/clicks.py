# clicks.py <raw>... <source.wav> (22050 Hz, S16 stereo): follow the source through the recording in steps of 128 frames; list the places where the position jumps
import sys,numpy as np
def wav(p):
    d=open(p,'rb').read(); i=d.index(b'data'); return np.frombuffer(d[i+8:i+8+(len(d)-i-8)//4*4],'<i2').reshape(-1,2).astype(float).mean(1)
y=wav(sys.argv.pop()); r=22050; W=256; H=128
from numpy.lib.stride_tricks import sliding_window_view as sw
Y=sw(y,W); 
F=np.fft.rfft(y,1<<18)
e=np.cumsum(np.r_[0,y*y]); en=np.sqrt(e[W:]-e[:-W])+1
for p in sys.argv[1:]:
    x=np.fromfile(p,'<i2').reshape(-1,2).astype(float).mean(1)
    pos=None; ev=[]; n=0; bad=0; start=None; badt=[]
    for i in range(0,len(x)-W,H):
        q=x[i:i+W]
        if q.std()<20:
            continue
        def score(a,b):
            a=max(0,a); b=min(len(y)-W,b); 
            if b<=a: return 0,0
            c=(Y[a:b]@q)/en[a:b]/np.sqrt((q*q).sum()+1); k=int(c.argmax()); return c[k],a+k
        c=0
        if pos is not None: c,k=score(pos+H-2,pos+H+3)
        if c<.995:
            C=np.fft.irfft(F*np.conj(np.fft.rfft(q,1<<18)))[:len(y)-W+1]/en[:len(y)-W+1]/np.sqrt((q*q).sum()+1); k=int(C.argmax()); c=C[k]
        n+=1
        if c<.99: bad+=1; badt.append(round((i)/r,2)); continue
        if pos is None: start=i/r
        else:
            d=(k-i)-off
            if d: ev.append((round(i/r,3),d))
        pos=k; off=k-i
        # keep following from here
    
    print(p,'start',start,'windows',n,'unmatched',bad,'jumps',len(ev)); print('  jumps (time, frames skipped +/repeated -):',ev[:40]); print('  unmatched at',sorted(set(badt))[:40])
