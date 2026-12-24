#!/bin/bash
# aprof.sh <script> <outdir> [from picture] [to picture]: our script on the ARM11 model; env DISC=<image or .gtp, full path> with ADN=<suffix of the data folder>
cd "$(dirname "$(readlink -f "$0")")/.."; AD=build/adata$ADN; mkdir -p $2 $AD; ln -sf "${DISC:-$PWD/../Gran Turismo (v1.0).bin}" $AD/disc.bin
python3 -I - $1 $2/s.txt <<'P'
import sys
K=dict(SELECT=1,START=8,UP=16,RIGHT=32,DOWN=64,LEFT=128,L2=256,R2=512,L1=1024,R1=2048,TRI=4096,CIR=8192,X=16384,SQR=32768)
ev=[];last=0;lines=[l.split() for l in open(sys.argv[1]) if l.strip() and l[0]!='#'];end=max(int(l[0]) for l in lines)
for l in lines:
    t=int(l[0])
    if l[1]=='shots':
        for x in range(t,end,int(l[2])):ev.append((x,1,'shot a%05d'%x))
    elif l[1]=='shot':ev.append((t,1,'shot a%05d'%t))
    elif l[1]=='end':ev.append((t,2,'end'))
    else:
        b=sum(K[k] for k in l[1].split('+'));ev+=[(t,0,'%x'%b),(t+int(l[2]) if len(l)>2 else t+4,0,'0')]
ev=[e for e in ev if e[0]<=end];ev.sort(key=lambda e:(e[0],e[1]))
open(sys.argv[2],'w').write(''.join('%d %s\n'%(e[0],e[2]) for e in ev))
P
timeout ${LIM:-100} build/arun build/arm/port.elf $AD $2/s.txt $2 $3 $4 > $2/log 2>&1; grep -A${TOP:-24} 'pictures:\|STOP' $2/log || tail -5 $2/log
