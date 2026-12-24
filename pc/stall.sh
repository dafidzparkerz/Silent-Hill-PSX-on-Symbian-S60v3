#!/bin/bash
# stall.sh places...: in each of these places (lines of build/points.txt) a state is saved, random keys follow, the state is loaded again: the game has to go on exactly as after the saving (sums of all parts but the sound's, see state.sh)
cd "$(dirname "$(readlink -f "$0")")/.."; mkdir -p build/run/sa; export FAST=1 UNPAUSE=1 OUT=build/run/sa SUMS="1 20 90"
one() { local p=$(sed -n ${1}p build/points.txt | awk '{print $1":"$2":"$3":"$4}') c=$(readlink -f build/run/sa)/c$1 k s="760 START;900 START;1100 START;1150 START;1200 START;1350 START;1450 give:160:15"; rm -rf $c; mkdir -p $c; s="$s;1475 go:$p;1830 START;1850 START;2100 STATE;2130 X;2400 UP 60;2480 X;2520 RIGHT 40;2570 UP 80;2660 SELECT;2800 SQR;2900 STATE;2930 DOWN;2960 X;3230 end"
 CARD=$c T=1 pc/cmp.sh "$s" p$1 50 > /dev/null 2>&1; rm -f $c/states/slot1; python3 -I - $1 "$(sed -n ${1}p build/points.txt | cut -d' ' -f5-)" build/run/sa/p$1/stdout <<'P'
import sys,re
t=open(sys.argv[3],errors='replace').read();r=[(int(m[1]),m[2].split()) for m in re.finditer(r'SUM (\d+): \w+ =(.*)',t)];n=len(r)//2;bad=[]
for (a,x),(b,y) in zip(r[:n],r[n:]):
    d=[i for i in range(10) if x[i]!=y[i] and i not in (0,1,2)]
    if a!=b or d:bad.append((a,b,d))
c=re.findall(r'.*(?:CRASH|HANG|SMASH|does not).*',t);print(sys.argv[1],sys.argv[2],'same' if r and n and not bad and not c and len(r)==6 else 'LOOK: %d sums %s %s'%(len(r),bad,c[:1]))
P
}; export -f one; printf '%s\n' "$@" | xargs -P4 -I{} bash -c 'one {}'
