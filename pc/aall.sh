#!/bin/bash
# aall.sh first last: the phone's program (its own addresses) in the emulator at these places: lamp, weapon, walking, shooting, inventory, map; four at a time. Prints what stopped; sheet build/run/aall.png
cd "$(dirname "$(readlink -f "$0")")/.."; S="760 START;900 START;1100 START;1150 START;1200 START;1350 START"; rm -rf build/run/aall; mkdir -p build/run/aall
for i in $(seq $1 $2); do echo "p$i $(sed -n ${i}p build/points.txt | cut -d' ' -f1-4)"; done > build/run/aall/list
AT=phone FORKS=build/run/aall/list FORKAT=1450 LIM=${LIM:-560} T=1 pc/arun.sh "$S;1460 give:224:1;1465 give:160:1;1680 START;1700 START;1730 CIR;1740 UP 60;1810 X;1830 UP+SQR 100;1940 shot;1950 R2+X 60;2020 SELECT;2090 shot;2100 X;2130 CIR;2150 SELECT;2200 TRI;2260 CIR;2280 TRI;2300 LEFT 30;2330 UP+SQR 90;2430 shot;2431 end" aall | head -2
n=0; for i in $(seq $1 $2); do f=build/run/aall/p$i.txt; if grep -q ^end: $f && ! grep -aq STOP $f; then n=$((n+1)); else echo "p$i $(sed -n ${i}p build/points.txt | cut -d' ' -f5-7): $(grep -a -A1 STOP $f | tr '\n' ' ' | cut -c1-160)"; fi; done; echo "$n places fine"
~/tools/recomp-venv/bin/python - $1 $2 <<'P'
import sys,glob
from PIL import Image,ImageDraw
a=range(int(sys.argv[1]),int(sys.argv[2])+1);im=Image.new('RGB',(12*164,((len(a)*3+11)//12)*124))
k=0
for n in a:
    for f in (sorted(glob.glob('build/run/aall/p%d/s*.ppm'%n))+[None]*3)[:3]:
        if f:im.paste(Image.open(f).resize((160,112)),(k%12*164,k//12*124+11));ImageDraw.Draw(im).text((k%12*164,k//12*124),'%d %s'%(n,f[-8:-4]),fill=(255,255,0))
        k+=1
im.save('build/run/aall.png')
P
