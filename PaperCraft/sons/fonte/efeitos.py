# Os efeitos do ateliê, sintetizados aqui (sem amostras de terceiros): o rascunho a lápis e o chocalho.
#
#     python3 PaperCraft/sons/fonte/efeitos.py [pasta]      refaz os .wav de PaperCraft/sons (numpy e scipy)
import os, sys
import numpy as np
from scipy.signal import butter, sosfilt, lfilter
from scipy.io import wavfile
SR=44100
def bp(x,lo,hi,o=2): return sosfilt(butter(o,[lo,hi],btype='band',fs=SR,output='sos'),x)
def rascunho(seed,dur,rising):
    """Um risco curto de lápis: a ponta raspa nas fibras (ruído com grão), mais forte no meio, com o papel ressoando por baixo."""
    r=np.random.default_rng(seed); n=int(dur*SR); t=np.arange(n)/SR; u=t/dur
    speed=np.sin(np.pi*np.clip(u,0,1))**.75*(.75+.25*(u if rising else 1-u))     # a mão acelera e freia
    # o grão: pancadinhas nas fibras, mais juntas quando a mão anda depressa
    grain=np.zeros(n); at=0.0
    while at<dur:
        i=int(at*SR); 
        if i<n: grain[i]+=r.uniform(.35,1.0)*(1 if r.random()<.5 else -1)
        v=speed[min(n-1,i)]+.12
        at+=r.exponential(1/ (2600*v))
    body=lfilter([1],[1,-.62],grain)
    hiss=r.normal(0,1,n)
    x=bp(body,1500,6200)*1.0+bp(hiss,2400,8200)*.16
    # a rugosidade do papel modula o som (o lápis salta de fibra em fibra)
    mod=.72+.28*sosfilt(butter(2,160,fs=SR,output='sos'),r.normal(0,1,n))*6
    x*=np.clip(mod,.25,1.5)*speed
    paper=bp(r.normal(0,1,n)*speed,260,620)*.10            # a folha sobre a mesa
    x=x+paper
    x=sosfilt(butter(1,6800,fs=SR,output='sos'),x)
    a=int(.003*SR); x[:a]*=np.linspace(0,1,a); b=int(.012*SR); x[-b:]*=np.linspace(1,0,b)
    return x
def dupla(seed):  # risco para lá e para cá
    a=rascunho(seed,.062,True); b=rascunho(seed+50,.050,False)*.7
    gap=int(.010*SR); out=np.zeros(len(a)+gap+len(b)); out[:len(a)]+=a; out[len(a)+gap:]+=b
    return out
def chocalho(seed):
    """Chocalho artesanal: sementes numa caixinha de papel (modelo de Cook: muitas batidas ao acaso, energia que decai e uma
    casca que ressoa). Duas sacudidas curtas e umas sementes que ainda rolam."""
    r=np.random.default_rng(seed); dur=.46; n=int(dur*SR)
    energy=np.zeros(n)
    for at,force,rise in ((.0,.85,.018),(.135,1.0,.016),(.262,.42,.014)):
        i=int(at*SR); k=np.arange(n-i)/SR
        energy[i:]+=force*np.where(k<rise,k/rise,np.exp(-(k-rise)/.045))
    hits=np.zeros(n); p=np.clip(energy,0,1.4)*.030
    where=r.random(n)<p
    hits[where]=r.uniform(.3,1,where.sum())*np.where(r.random(where.sum())<.5,-1,1)*np.sqrt(energy[where])
    # cada semente é um estalinho seco; a casca de papelão soa por volta de 2,1 e 3,4 kHz, larga
    seed_click=np.exp(-np.arange(int(.0022*SR))/(.00045*SR))*r.normal(0,1,int(.0022*SR))
    x=np.convolve(hits,seed_click)[:n]
    def reson(x,f,q,g):
        w=2*np.pi*f/SR; al=np.sin(w)/(2*q); b=np.array([al,0,-al]); a=np.array([1+al,-2*np.cos(w),1-al]); return g*lfilter(b/a[0],a/a[0],x)
    y=reson(x,2100,3.2,1.0)+reson(x,3400,3.6,.85)+reson(x,5600,4,.35)+reson(x,760,2.2,.30)
    y=sosfilt(butter(2,8200,fs=SR,output='sos'),y)
    b=int(.05*SR); y[-b:]*=np.linspace(1,0,b)
    return y
def norm(x,db,peak=.7):
    x=x-x.mean(); w=np.sqrt(np.mean(x[np.abs(x)>np.abs(x).max()*.02]**2)); g=min(10**(db/20)/w,peak/np.abs(x).max()); return x*g
out=sys.argv[1] if len(sys.argv)>1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.makedirs(out,exist_ok=True)
def save(name,x): wavfile.write(f'{out}/{name}.wav',SR,(x*32767).astype(np.int16)); print(name,f'{len(x)/SR*1000:.0f} ms','pico %.2f'%np.abs(x).max(),'rms %.1f dB'%(20*np.log10(np.sqrt(np.mean(x**2)))),os.path.getsize(f'{out}/{name}.wav'),'bytes')
for i,x in enumerate((rascunho(3,.078,True),rascunho(8,.070,False),rascunho(21,.086,True),dupla(33))): save(f'rascunho-{i+1}',norm(x,-23))
for i,s in enumerate((5,12)): save(f'chocalho-{i+1}',norm(chocalho(s),-20))
