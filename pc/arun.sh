#!/bin/bash
# arun.sh "script" name [from picture] [to picture]: the ARM code in the emulator, same scripts as cmp.sh; with from/to the time each function takes. LIM = seconds
cd "$(dirname "$(readlink -f "$0")")/.."; O=build/run/$2; C=${CARD:-$O/card}; mkdir -p $O $C; rm -f $O/*.ppm; ln -sf "$(readlink -f "${DISC:-../Silent Hill (v1.1).bin}")" $C/disc.bin
python3 - "$1" > $O/script <<'P'
import sys
K={n:1<<i for i,n in enumerate('SELECT L3 R3 START UP RIGHT DOWN LEFT L2 R2 L1 R1 TRI CIR X SQR STATE'.split())};E=[];D=[]
for l in sys.argv[1].split(';'):
    w=l.split()
    if not w:continue
    t=int(w[0])
    if w[1]=='shot':D.append((t,'shot s%05d'%t))
    elif w[1]=='shots':D+=[(t+k*int(w[2]),'shot s%05d'%(t+k*int(w[2]))) for k in range(60)]
    elif w[1]=='end' or ':' in w[1]:D.append((t,w[1]))
    else:b=sum(K[k] for k in w[1].split('+'));E+=[(t,b,1),(t+(int(w[2]) if len(w)>2 else 4),b,0)]
for t in sorted({e[0] for e in E}):
    b=0
    for s in E:
        if s[2] and s[0]<=t:
            e=min(x[0] for x in E if not x[2] and x[1]==s[1] and x[0]>s[0])
            if e>t:b|=s[1]
    D.append((t,'%x'%b))
end=[t for t,x in D if x=='end'][0]
for t,x in sorted(D,key=lambda q:q[0]):
    if t<=end:print(t,x)
P
timeout ${LIM:-55} build/arun${AT:+p} build/arm/${AT:-port}.elf $C $O/script $O $3 $4 > $O/stdout 2>&1; echo "status $?"; tail -${T:-12} $O/stdout | cut -c1-220
~/tools/recomp-venv/bin/python - $O <<'P'
import sys,glob
from PIL import Image,ImageDraw
f=sorted(glob.glob(sys.argv[1]+'/*.ppm'))[:24]
if f:
    w=min(len(f),4);im=Image.new('RGB',(w*324,((len(f)+w-1)//w)*254))
    for i,x in enumerate(f):
        p=(i%w*324,i//w*254);im.paste(Image.open(x),(p[0],p[1]+12));ImageDraw.Draw(im).text((p[0]+2,p[1]),x.split('/')[-1],fill=(255,255,0))
    im.save(sys.argv[1]+'.png')
P
