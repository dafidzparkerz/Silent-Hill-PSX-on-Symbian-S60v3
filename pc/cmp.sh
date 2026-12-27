#!/bin/bash
# cmp.sh "script" name [seconds]: runs the test program with the lines of the script (separated by ;) and puts its pictures into one sheet out/NAME.png
cd "$(dirname "$(readlink -f "$0")")/.."; O=${OUT:-build/run}/$2; mkdir -p $O; rm -f $O/*.ppm; tr ';' '\n' <<< "$1" > $O/script; unshare -Urpf --kill-child timeout ${3:-50} ${BIN:-build/shpc} "${DISC:-../Silent Hill (v1.1).bin}" $O/script $O > $O/stdout 2>&1; echo "status $?"; tail -${T:-12} $O/stdout | cut -c1-300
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
