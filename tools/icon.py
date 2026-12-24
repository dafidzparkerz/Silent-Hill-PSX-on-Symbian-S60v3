#!/usr/bin/env python3
"""icon.py: the launcher icon, cut from the game's own title screen (TIM/TITLE_E.TIM of the user's disc, unpacked in ../ref/assets): the logo's two words one above the other, the picture behind them unchanged.
icon.bmp comes from the disc: never publish it."""
import os, struct
from PIL import Image, ImageDraw, ImageFilter
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); D=R+'/symbian/data/'; L=Image.LANCZOS; N,Z=68,4; n=N*Z
def tim16(f):
    d=open(f,'rb').read(); k,fl=struct.unpack_from('<II',d); p=8; pal=None; c5=lambda v:tuple((v>>s&31)*255//31 for s in (0,5,10)); assert k==16
    if fl&8: b,x,y,w,h=struct.unpack_from('<IHHHH',d,p); pal=[c5(v) for v in struct.unpack_from('<%dH'%(w*h),d,p+12)]; p+=b
    b,x,y,w,h=struct.unpack_from('<IHHHH',d,p); q=d[p+12:p+12+w*h*2]
    if fl&7==1: im=Image.new('RGB',(w*2,h)); im.putdata([pal[c] for c in q])
    else: assert fl&7==2; im=Image.new('RGB',(w,h)); im.putdata([c5(v) for v in struct.unpack('<%dH'%(w*h),q)])
    return im
t=tim16(R+'/../ref/assets/USA/TIM/TITLE_E.TIM').resize((640,480),L)         # the television shows the 320x480 dots as 4:3
def ink(box): c=t.crop(box); m=Image.new('L',c.size); m.putdata([max(0,min(255,(min(p)-95)*3)) for p in c.getdata()]); return m
silent,hill=ink((36,112,370,182)),ink((392,112,592,182))
b=t.copy(); p=b.load(); Y0,Y1=108,186                                        # the logo's line taken out of the picture: from the row above it to the row below
for x in range(640):
    for y in range(Y0,Y1): f=(y-Y0)/(Y1-Y0); p[x,y]=tuple(int(p[x,Y0-1][i]*(1-f)+t.getpixel((x,Y1))[i]*f) for i in range(3))
im=b.crop((136,34,512,410)).resize((n,n),L)
def put(m,x0,x1,y,h):
    q=m.resize((x1-x0,h),L); s=Image.new('L',(n,n)); s.paste(q,(x0,y)); g=s.filter(ImageFilter.GaussianBlur(Z)).point(lambda v:min(255,v*2)); im.paste((8,8,20),(0,0),g); im.paste((244,244,248),(0,0),s)
put(silent,8*Z,60*Z,11*Z,13*Z); put(hill,16*Z,52*Z,26*Z,13*Z)
m=Image.new('L',(n,n)); ImageDraw.Draw(m).rounded_rectangle((3*Z,3*Z,(N-3)*Z-1,(N-3)*Z-1),13*Z,fill=255)
i=im.resize((N,N),L); m=m.resize((N,N),L); i.save(D+'icon.bmp'); m.save(D+'icon_mask.bmp')
o=Image.new('RGB',(560,290),(200,205,215)); o.paste(i.resize((272,272),0),(5,5),m.resize((272,272),0)); o.paste(i,(320,40),m); o.paste(im.resize((42,42),L),(420,52),m.resize((42,42),L)); o.paste(im.resize((136,136),L),(320,130),m.resize((136,136),L)); o.save(R+'/build/icon.png')
