# "Ateliê à tarde": bossa nova instrumental original do FlipPad (tela Criar Novo). Tudo é sintetizado aqui: cordas de náilon por
# modelo físico (Karplus-Strong estendido), a caixa do violão por ressonâncias, ganzá e aro muito leves. Sem amostras de terceiros.
#
#     python3 PaperCraft/sons/fonte/bossa_nova.py      refaz PaperCraft/sons/bossa-nova.mp3 (numpy, scipy e ffmpeg com LAME)
#
# O laço tem 32 compassos a 112 por minuto (68,571 s). O arquivo leva mais meio segundo de cada lado, para o aplicativo emendar
# uma volta na outra sem falha (o MP3 acrescenta silêncio nas pontas): ver kLoopUs e kPreRollUs em PaperCraft/src/AtelierSounds.cpp.
import os, subprocess, sys, tempfile
import numpy as np
from scipy.signal import lfilter, butter, sosfilt, fftconvolve
SR=44100
rng=np.random.default_rng(20261230)
BPM=112.0            # semínima
E8=60.0/BPM/2        # colcheia
BARS=32
BAR=8*E8
TOTAL=BARS*BAR
def hz(m): return 440.0*2**((m-69)/12.0)

_cache={}
def string(m, dur, vel, pos=0.18, bright=1.0, seed=0):
    """Uma corda de náilon tocada com o dedo. dur = até abafar (s); vel 0..1."""
    f=hz(m); n=int((dur+0.35)*SR)
    key=(m,round(dur,3),round(vel,2),round(pos,3),round(bright,2),seed)
    if key in _cache: return _cache[key]
    r=np.random.default_rng(seed*7919+m)
    out=np.zeros(n)
    # excitação: a polpa do dedo solta a corda (triângulo curto) + um pouco de ruído de pele, escurecidos pela força
    period=SR/f
    width=int(period*0.42)
    tri=np.concatenate([np.linspace(0,1,max(2,int(width*0.62))),np.linspace(1,0,max(2,int(width*0.38)))])
    ex=np.zeros(int(period*1.05)+8)
    ex[:len(tri)]=tri-tri.mean()*0.9
    noise=r.normal(0,1,len(ex))*np.exp(-np.arange(len(ex))/(0.0016*SR))
    ex=ex+noise*0.10*bright
    cut=min(6500,(900+3600*vel)*bright+f*1.6)
    ex=sosfilt(butter(2,cut,fs=SR,output='sos'),ex)
    # ponto do toque: apaga harmônicos (pente)
    d=max(1,int(round(period*pos)))
    comb=np.zeros(len(ex)+d); comb[:len(ex)]+=ex; comb[d:]-=ex*0.86
    # perdas: as graves (bordões) soam mais; os agudos de náilon morrem logo
    t60=np.interp(m,[40,50,59,69,81],[5.4,5.0,4.4,3.9,3.2])
    s=np.interp(m,[40,50,59,69,81],[0.30,0.26,0.22,0.16,0.10])   # filtro de perda (média ponderada)
    for det,amp,k in ((0.0,0.72,1.0),(0.35,0.34,0.62)):  # duas polarizações: decaimento em dois tempos e um batimento leve
        ff=f*2**(det/1200.0)
        g=10**(-3.0/(t60*k*ff))
        # atraso total = N + frac + s (a média de dois pontos atrasa s amostras)
        D=SR/ff - s
        N=int(np.floor(D)); fr=D-N
        # interpolação linear do atraso combinada com o filtro de perda
        a=np.zeros(N+3); a[0]=1
        h=np.convolve([1-fr,fr],[1-s,s])
        a[N]-=g*h[0]; a[N+1]-=g*h[1]; a[N+2]-=g*h[2]
        x=np.zeros(n); L=min(n,len(comb)); x[:L]=comb[:L]
        out+=amp*lfilter([1.0],a,x)
    # abafar: a mão pousa na corda
    env=np.ones(n); k0=int(dur*SR); rel=np.exp(-np.arange(n-k0)/(0.050*SR if m>52 else 0.085*SR)); env[k0:]=rel
    out*=env
    out*=vel**1.15/ (np.max(np.abs(out[:int(0.05*SR)]))+1e-9)
    _cache[key]=out
    return out

# A caixa do violão: poucas ressonâncias largas (ar ~102 Hz, tampo ~196 e ~ 268 Hz, e algumas acima), somadas ao som da corda
def body(x):
    y=x*0.62
    for f0,q,g in ((102,12,0.34),(196,16,0.33),(268,20,0.22),(392,16,0.17),(545,14,0.12),(810,10,0.09),(1320,7,0.06)):
        w=2*np.pi*f0/SR; al=np.sin(w)/(2*q)
        b=np.array([al,0,-al]); a=np.array([1+al,-2*np.cos(w),1-al])
        y+=g*lfilter(b/a[0],a/a[0],x)*3.0
    return sosfilt(butter(2,7200,fs=SR,output='sos'),y)

n_total=int(round(TOTAL*SR))
def track(): return np.zeros(n_total*2)     # duas voltas: a segunda já tem as caudas da primeira (laço sem emenda)
def put(buf,t,x,g=1.0):
    i=int(round(t*SR))
    for lap in (0,1):
        j=i+lap*n_total
        if j<0: j+=n_total*2
        e=min(len(buf),j+len(x)); 
        if e>j: buf[j:e]+=x[:e-j]*g
        if j+len(x)>len(buf) and lap==1: pass

# ------------------------------------------------------------------ harmonia (original), em ré maior
#   nome, baixos (dedão: tempo 1 e tempo 3), acorde (indicador, médio, anelar)
C={ 'D9' :((50,45),(57,61,64,66)), 'D69':((50,45),(57,59,64,66)), 'Em9':((40,47),(55,59,62,66)), 'A13':((45,40),(55,61,66)),
    'F#m7':((42,49),(57,61,64)),   'B7b9':((47,42),(57,60,63)),   'A7b9':((45,40),(55,58,61,66)), 'Gmaj7':((43,50),(59,62,66)),
    'Gm6':((43,50),(58,62,64)),    'D/F#':((42,45),(57,61,66)),   'Fdim':((41,47),(56,59,62)),    'Em7':((40,47),(55,59,62)),
    'Eb7':((51,46),(55,61,65)),    'A7sus':((45,40),(55,62,64)),  'Bm7':((47,42),(57,62,66)),     'E9':((40,47),(56,62,66)) }
A1=['D9','D69','Em9','A13','F#m7','B7b9','Em9','A7b9']
A2=['D9','D69','Em9','A13','F#m7','B7b9','E9','A13']
B =['Gmaj7','Gm6','D/F#','Fdim','Em7','Eb7','D9','A7sus']
A3=['D9','Bm7','Em9','A13','F#m7','Fdim','Em9','A7b9']
FORM=A1+A2+B+A3
# batida de dois compassos (colcheias): onde os dedos puxam o acorde e quanto ele soa
P1=[(0,2.8,.72),(3,2.8,.84),(6,1.9,.68)]
P2=[(1,2.7,.78),(4,1.9,.70),(6,1.0,.58),(7,2.4,.82)]    # o último antecipa o compasso seguinte
P3=[(0,2.6,.68),(3,2.8,.82),(6,1.9,.70)]
P4=[(1,1.9,.76),(3,1.9,.64),(5,1.9,.74),(7,2.4,.80)]
gL,gR,mel=track(),track(),track()
def human(ms): return rng.normal(0,ms/1000.0)
for bar,name in enumerate(FORM):
    t0=bar*BAR
    bass,chord=C[name]
    nxt=C[FORM[(bar+1)%BARS]][1]
    pattern=(P1,P2,P3,P4)[bar%4]
    section=bar//8
    for i,(e,b) in enumerate(((0,bass[0]),(4,bass[1]))): # o dedão: redondo e firme
        v=(.80,.66)[i]*(1+rng.normal(0,.04))
        x=string(b,E8*4.0,v,pos=.24,bright=.72,seed=int(rng.integers(3)))
        put(gL,t0+e*E8+human(4),x,.50); put(gR,t0+e*E8+human(4),x,.44)
    for e,length,v in pattern:
        notes=nxt if e==7 else chord # antecipação: o acorde do compasso seguinte chega meia batida antes
        t=t0+e*E8+(0.012 if e%2 else 0)+human(5)   # um balanço mínimo nas colcheias fracas
        for k,m in enumerate(notes):
            vv=v*(.60+.06*k)*(1+rng.normal(0,.06))
            x=string(m,E8*length,vv,pos=.16+.02*k,bright=.86,seed=int(rng.integers(4)))
            pan=.42+.05*k
            put(gL,t+k*.0035+human(1.2),x,.36*(1-pan)*2*.5); put(gR,t+k*.0035,x,.36*pan*2*.5)
# ------------------------------------------------------------------ melodia (original): poucas notas, na segunda parte de cada frase
#   (compasso, colcheia, nota, duração em colcheias, força)
M=[(8,2,78,3,.62),(8,5,76,2,.52),(8,7,73,5,.58),(9,6,74,1.8,.50),(10,0,71,3.6,.56),(10,5,74,2.6,.52),(11,0,73,2.4,.54),(11,3,69,4.6,.56),
   (12,2,76,2.8,.60),(12,5,73,2.6,.52),(13,0,72,3.4,.58),(13,4,69,3.4,.50),(14,1,74,2.6,.56),(14,4,71,2,.50),(14,6,68,2,.48),(15,0,69,5.6,.54),
   (16,1,78,2.6,.62),(16,4,79,1.8,.56),(16,6,78,2.4,.56),(17,1,76,2.4,.56),(17,4,74,3.6,.54),(18,1,73,2.6,.56),(18,4,78,3.4,.58),(19,2,74,2.4,.52),(19,5,71,2.6,.50),
   (20,1,71,2.6,.54),(20,4,74,1.8,.52),(20,6,79,2.6,.60),(21,2,77,2.4,.56),(21,5,73,2.4,.52),(22,0,76,2.6,.56),(22,3,73,1.8,.50),(22,5,69,5,.56),
   (24,3,81,2.6,.58),(24,6,78,2.4,.54),(25,2,74,4.4,.54),(26,3,79,2.4,.56),(26,6,78,1.6,.52),(27,0,76,5,.56),(28,2,73,2.6,.52),(28,5,76,2.4,.54),(29,1,74,2.4,.50),(29,4,71,3.4,.50),
   (30,2,74,2,.52),(30,4,71,2,.48),(30,6,69,1.8,.48),(31,0,67,2.6,.48),(31,3,70,2,.46),(31,5,69,3,.50)]
for b,e,m,d,v in M:
    x=string(m,E8*d*.97,v,pos=.13,bright=1.05,seed=int(rng.integers(3)))
    # um vibrato bem leve nas notas longas (a mão esquerda)
    if d>=3.4:
        t=np.arange(len(x))/SR; dep=0.00016*np.clip((t-.25)/.5,0,1); idx=np.arange(len(x))+dep*SR*np.sin(2*np.pi*4.8*t)
        x=np.interp(idx,np.arange(len(x)),x)
    put(mel,b*BAR+e*E8+(0.012 if int(e)%2 else 0)+human(6),x,.66)
# ------------------------------------------------------------------ ganzá e aro, quase escondidos
shk,rim=track(),track()
def shaker(v,length):
    n=int(length*SR); x=rng.normal(0,1,n)
    x=sosfilt(butter(2,[4200,9500],btype='band',fs=SR,output='sos'),x)
    a=int(.012*SR); e=np.concatenate([np.linspace(0,1,a)**2,np.exp(-np.arange(n-a)/(.020*SR))])
    return x*e*v
for k in range(BARS*8):
    strong={0:.55,1:.30,2:.80,3:.36,4:.55,5:.30,6:.86,7:.40}[k%8]
    if k<16: strong*=k/16*.6+.4*1.0
    put(shk,k*E8+(0.012 if k%2 else 0)+human(3),shaker(strong*(1+rng.normal(0,.12)),.085),.062)
def click(v):
    n=int(.05*SR); t=np.arange(n)/SR
    return v*(np.sin(2*np.pi*1650*t)*np.exp(-t/.006)+.55*np.sin(2*np.pi*620*t)*np.exp(-t/.010)+.12*rng.normal(0,1,n)*np.exp(-t/.002))
for bar in range(8,BARS):
    for e in ((0,3,6) if bar%2==0 else (2,5)): put(rim,bar*BAR+e*E8+human(4),click(.6*(1+rng.normal(0,.1))),.066)
# ------------------------------------------------------------------ mesa: caixa do violão, sala, conjunto
gL,gR,m1=body(gL),body(gR),body(mel)
L=gL+m1*.80+shk*.75+rim*.9; R=gR+m1*.98+shk*1.15+rim*.7
def room(seed,t60=1.05,pre=.014):
    r=np.random.default_rng(seed); n=int(1.6*SR); t=np.arange(n)/SR
    x=r.normal(0,1,n)*10**(-3*t/t60)
    lo=sosfilt(butter(1,3400,fs=SR,output='sos'),x)
    lo=sosfilt(butter(1,180,btype='high',fs=SR,output='sos'),lo)
    out=np.zeros(n+int(pre*SR)); out[int(pre*SR):]=lo
    for d,g in ((.009,.5),(.017,.38),(.023,.30),(.031,.22)): out[int(d*SR*(1+.03*seed))]+=g*6
    return out/np.sqrt(np.sum(out**2))
wetL=fftconvolve(L*.8+R*.2,room(1))[:len(L)]; wetR=fftconvolve(R*.8+L*.2,room(2))[:len(R)]
L=L+.26*wetL; R=R+.26*wetR
hp=butter(2,42,btype='high',fs=SR,output='sos'); L,R=sosfilt(hp,L),sosfilt(hp,R)
# a segunda volta (já com as caudas) é o laço
mix=np.stack([L,R],1)
loop=mix[n_total:2*n_total]
peak=np.max(np.abs(loop)); loop=np.tanh(loop/peak*1.15)/np.tanh(1.15)
rms=np.sqrt(np.mean(loop**2)); target=10**(-21/20)
loop=loop*min(target/rms, .80/np.max(np.abs(loop)))
pre=int(.5*SR)
full=np.concatenate([loop[-pre:],loop,loop[:pre]])
from scipy.io import wavfile
target=sys.argv[1] if len(sys.argv)>1 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),'bossa-nova.mp3')
with tempfile.TemporaryDirectory() as d:
    wav=os.path.join(d,'bossa.wav')
    wavfile.write(wav,SR,(full*32767).astype(np.int16))
    subprocess.run(['ffmpeg','-y','-v','error','-i',wav,'-ar','32000','-c:a','libmp3lame','-b:a','96k',target],check=True)
rm=lambda a:20*np.log10(np.sqrt(np.mean(a[n_total:]**2))+1e-9)
print('níveis dB: acordes+baixo',rm(gL+gR),'melodia',rm(m1*1.78),'ganzá',rm(shk*1.9),'aro',rm(rim*1.6))
print('laço',len(loop),'amostras =',len(loop)/SR,'s; pico',np.max(np.abs(loop)),'rms dB',20*np.log10(np.sqrt(np.mean(loop**2))))
print('emenda: salto',np.abs(loop[0]-loop[-1]).max(),' salto médio entre amostras',np.abs(np.diff(loop,axis=0)).mean(), 'max', np.abs(np.diff(loop,axis=0)).max())
