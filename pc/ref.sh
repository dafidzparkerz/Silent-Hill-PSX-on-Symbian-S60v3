#!/bin/bash
# ref.sh "script" name: the original game in the reference emulator; lines "<frame> b<hex pad bits>" (START 8, CROSS 4000), "<frame> shot", "<frame> end", separated by ;  -> build/ref/NAME.png. REFDIR holds ref (gcc pc/ref.c -ldl) and pcsx_rearmed_libretro.so
cd "$(dirname "$(readlink -f "$0")")/.."; G=${REFDIR:-../../turismo/port/build/ref}; O=build/ref/$2; mkdir -p $O; rm -f $O/*.ppm; tr ';' '\n' <<< "$1" > $O/script; timeout ${3:-55} $G/ref $G/pcsx_rearmed_libretro.so "../Silent Hill (v1.1).cue" $O $O/script 2>&1 | tail -1
~/tools/recomp-venv/bin/python - $O <<'P'
import sys,glob
from PIL import Image,ImageDraw
f=sorted(glob.glob(sys.argv[1]+'/r*.ppm'))[:24]
if f:
    w=min(len(f),4);im=Image.new('RGB',(w*324,((len(f)+w-1)//w)*254))
    for i,x in enumerate(f):
        p=(i%w*324,i//w*254);q=Image.open(x);im.paste(q,(p[0],p[1]+12+(240-q.size[1])//2));ImageDraw.Draw(im).text((p[0]+2,p[1]),x.split('/')[-1],fill=(255,255,0))
    im.save(sys.argv[1]+'.png')
P
