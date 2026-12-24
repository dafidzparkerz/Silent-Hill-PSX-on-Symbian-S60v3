#!/bin/bash
# fogcmp.sh place...: the same picture with the console's two polygons and with our one; sheet build/run/fog.png (old, new, difference x8) and the mean difference in 5 bit steps
cd "$(dirname "$(readlink -f "$0")")/.."; export OUT=build/run/fog FAST=1; mkdir -p $OUT
one() { read -r m x p z name <<< "$(sed -n ${1}p build/points.txt)"; [ $2 = old ] && export OLDFOG=1; T=1 pc/cmp.sh "760 START;900 START;1100 START;1150 START;1200 START;1350 START;1450 go:$m:$x:$p:$z;1460 give:224:1;1465 give:160:1;1680 START;1700 START;1730 CIR;1740 UP 900;1762 shot;1850 shot;1851 end" $2$1 60 > /dev/null; }
export -f one; for i in "$@"; do echo $i old; echo $i new; done | xargs -P4 -L1 bash -c 'one $0 $1'
~/tools/recomp-venv/bin/python - "$@" <<'P'
import sys,glob
import numpy as np
from PIL import Image,ImageDraw
a=sys.argv[1:];im=Image.new('RGB',(980,len(a)*254))
for i,n in enumerate(a):
    o=sorted(glob.glob('build/run/fog/old%s/*.p[pn][mg]'%n))[-1];w=o.replace('/old','/new');A=Image.open(o).convert('RGB');B=Image.open(w).convert('RGB')
    x=np.asarray(A).astype(int);y=np.asarray(B).astype(int);d=(y-x)/8
    m=lambda q:q[:q.shape[0]//4*4,:q.shape[1]//4*4].reshape(q.shape[0]//4,4,-1,4,3).mean((1,3))
    s=(m(y)-m(x))/8
    print(n,'mean %.3f  |d| %.3f  worst %d; over 4x4: |d| %.3f worst %.2f'%(d.mean(),abs(d).mean(),abs(d).max(),abs(s).mean(),abs(s).max()))
    im.paste(A,(0,i*254+12));im.paste(B,(326,i*254+12));im.paste(Image.fromarray(np.clip(abs(y-x)*8,0,255).astype('uint8')),(652,i*254+12))
im.save('build/run/fog.png')
P
grep -ah ^fog: build/run/fog/new*/stdout
