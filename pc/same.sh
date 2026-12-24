#!/bin/bash
# same.sh old-program place...: pictures of build/shpc against those of another build of it (must be the same); four pictures a place
cd "$(dirname "$(readlink -f "$0")")/.."; export OUT=build/run/same FAST=1 OLD=$1; shift; rm -rf $OUT; mkdir -p $OUT
one() { read -r m x p z name <<< "$(sed -n ${1}p build/points.txt)"; [ $2 = old ] && export BIN=$OLD; T=1 pc/cmp.sh "760 START;800 shot;900 START;1100 START;1150 START;1200 START;1350 START;1450 go:$m:$x:$p:$z;1460 give:224:1;1465 give:160:1;1680 START;1700 START;1730 CIR;1740 UP 900;1762 shot;1850 shot;1900 RIGHT 40;1990 shot;1991 end" $2$1 60 > /dev/null; }
export -f one; for i in "$@"; do echo $i old; echo $i new; done | xargs -P4 -L1 bash -c 'one $0 $1'
~/tools/recomp-venv/bin/python - "$@" <<'P'
import sys,glob
import numpy as np
from PIL import Image
bad=0
for n in sys.argv[1:]:
    r=[]
    for o in sorted(glob.glob('build/run/same/old%s/*.p[pn][mg]'%n)):
        x=np.asarray(Image.open(o).convert('RGB')).astype(int);y=np.asarray(Image.open(o.replace('/old','/new')).convert('RGB')).astype(int);d=abs(x-y)
        r.append('same' if not d.any() else '%d pixels, worst %d'%(d.any(2).sum(),d.max()//8));bad+=bool(d.any())
    print(n,r if any(q!='same' for q in r) else 'same (%d)'%len(r))
P
