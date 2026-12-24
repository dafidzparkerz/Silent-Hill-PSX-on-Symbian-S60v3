#!/bin/bash
# aplace.sh place...: ARM time per picture at these places of build/points.txt (lamp on, walking), four at a time; sheet build/run/ap.png
cd "$(dirname "$(readlink -f "$0")")/.."; S="760 START;900 START;1100 START;1150 START;1200 START;1350 START"; rm -rf build/run/ap; mkdir -p build/run/ap
for i in "$@"; do echo "p$i $(sed -n ${i}p build/points.txt | cut -d' ' -f1-4)"; done > build/run/ap/list
FORKS=build/run/ap/list FORKAT=1450 OFF=${OFF:-316} LIM=110 T=3 pc/arun.sh "$S;1460 give:224:1;1465 give:160:1;1680 START;1700 START;1730 CIR;1740 UP 900;${SHOT:-1762} shot;2600 end" ap 10 $((10+${NP:-6})) | head -4
for i in "$@"; do f=build/run/ap/p$i.txt; echo "$i $(sed -n ${i}p build/points.txt | cut -d' ' -f5): $(grep -a pictures: $f | sed 's/.*each -> //;s/ at 600.*//') = $(grep -aE '^ *[0-9.]+ ms' $f | head -${N:-7} | awk '{printf "%s %s, ",$NF,$1}')$(grep -aE 'STOP|exit' $f)"; grep -a ^env: $f; done
~/tools/recomp-venv/bin/python - "$@" <<'P'
import sys,glob
from PIL import Image,ImageDraw
im=Image.new('RGB',(1296,254*((len(sys.argv)+2)//4)))
for i,n in enumerate(sys.argv[1:]):
    f=glob.glob('build/run/ap/p%s/s*.ppm'%n)
    if f:im.paste(Image.open(f[0]),(i%4*324,i//4*254+12));ImageDraw.Draw(im).text((i%4*324,i//4*254),n,fill=(255,255,0))
im.save('build/run/ap.png')
P
