#!/usr/bin/env python3
"""art.py: launcher pictures (the icon: icon.py), drawn here from scratch (nothing from the game): a street lamp and bare trees in the fog"""
import os, struct, math, random
from PIL import Image, ImageDraw, ImageFilter, ImageChops
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); D=R+'/symbian/data/'; S=4
def save565(im,name):
    w,h=im.size; p=[[float(v) for v in c] for c in im.getdata()]; out=bytearray()
    for y in range(h):
        for x in range(w):
            c=p[y*w+x]; q=[]
            for k,n in enumerate((31,63,31)):
                v=max(0,min(255,c[k])); i=int(v*n/255+.5); q.append(i); e=v-i*255/n
                for dx,dy,f in ((1,0,7/16),(-1,1,3/16),(0,1,5/16),(1,1,1/16)):
                    if 0<=x+dx<w and y+dy<h: p[(y+dy)*w+x+dx][k]+=e*f
            out+=struct.pack('<H',q[0]<<11|q[1]<<5|q[2])
    open(D+name,'wb').write(out)
def mix(a,b,t): return tuple(int(a[i]+(b[i]-a[i])*t) for i in range(3))
def tree(d,x,y,l,a,w,c,r):                                  # a bare tree: each branch splits in two or three
    if l<3*S: return
    X,Y=x+math.cos(a)*l,y+math.sin(a)*l; d.line((x,y,X,Y),fill=c,width=max(1,int(w)))
    for k in range(r.choice((2,2,3))): tree(d,X,Y,l*r.uniform(.62,.82),a+r.uniform(-.62,.62),w*.66,c,r)
FAR,NEAR=(118,120,130),(20,21,27)
def scene(seed=3):
    W,H=320*S,240*S; r=random.Random(seed); im=Image.new('RGB',(W,H)); d=ImageDraw.Draw(im); hz=int(H*.62)
    for y in range(H): d.line((0,y,W,y),fill=mix((46,48,58),FAR,min(1,y/hz)**1.6) if y<hz else mix(FAR,(34,35,42),((y-hz)/(H-hz))**.55))
    for k,(t,n) in enumerate(((.82,5),(.55,4),(.22,2))):      # three rows, the nearer the darker
        lay=im.copy(); d=ImageDraw.Draw(lay); c=mix(NEAR,FAR,t)
        if k==0:
            for i in range(7): x=W*(i/6.2-.05); h=H*r.uniform(.16,.34); d.rectangle((x,hz-h,x+W*r.uniform(.10,.15),hz+4*S),fill=c)
        for i in range(n):
            x=W*((i+.5)/n+r.uniform(-.06,.06)) if k<2 else W*(.04+.92*i); tree(d,x,hz+H*(.03+.10*k),H*(.10+.055*k),-math.pi/2+r.uniform(-.1,.1),(3+4*k)*S,c,r)
        im=lay.filter(ImageFilter.GaussianBlur((2.2-k)*S*.6+.1))
    d=ImageDraw.Draw(im); d.polygon((W*.20,H,W*.80,H,W*.56,hz,W*.47,hz),fill=(52,53,61))             # the road
    for i in range(9): t=(i/9)**2.0; u=((i+.5)/9)**2.0; y0,y1=hz+(H-hz)*t,hz+(H-hz)*u; c=W*.515-W*.015*t; d.polygon((c-W*.003-W*.008*t,y0,c+W*.003+W*.008*t,y0,c+W*.003+W*.008*u,y1,c-W*.003-W*.008*u,y1),fill=(120,118,108))
    x,y=W*.24,H*.20; d.line((x,H*.93,x,y),fill=(16,16,20),width=int(3.4*S)); d.line((x,y,x+W*.085,y-H*.012),fill=(16,16,20),width=int(2.2*S)); lx,ly=x+W*.088,y
    g=Image.new('L',(W,H)); e=ImageDraw.Draw(g)
    for k in range(26,0,-1): q=k/26; e.ellipse((lx-W*.27*q,ly-W*.27*q,lx+W*.27*q,ly+W*.27*q),fill=int(175*(1-q)**1.7))
    cone=Image.new('L',(W,H)); ImageDraw.Draw(cone).polygon((lx-W*.012,ly,lx+W*.012,ly,lx+W*.17,H*.93,lx-W*.17,H*.93),fill=60); g=ImageChops.lighter(g,cone.filter(ImageFilter.GaussianBlur(9*S)))
    im.paste((255,224,164),(0,0),g); d=ImageDraw.Draw(im); d.ellipse((lx-W*.017,ly-H*.012,lx+W*.017,ly+H*.016),fill=(255,244,214))
    fog=Image.effect_noise((40,30),70).resize((W,H),Image.BICUBIC).filter(ImageFilter.GaussianBlur(10*S)); m=fog.point(lambda v:max(0,min(255,(v-108)*3))); im=Image.composite(Image.blend(im,Image.new('RGB',(W,H),(128,130,140)),.30),im,m)
    d=ImageDraw.Draw(im)
    for i in range(170): x,y,q=r.random()*W,r.random()*H,r.choice((1,1,1.6,2.4))*S*.45; d.ellipse((x-q,y-q,x+q,y+q),fill=mix((150,152,160),(236,236,240),r.random()))
    return im
def shade(im,f):
    p=im.load(); w,h=im.size
    for y in range(h):
        for x in range(w): k=f(x/w,y/h); p[x,y]=tuple(int(v*k) for v in p[x,y])
    return im
if __name__=='__main__':
    random.seed(1); os.makedirs(D,exist_ok=True); im=scene().resize((320,240),Image.LANCZOS)
    a=shade(im.copy(),lambda x,y:1 if x<.40 else max(.40,1-(x-.40)*3.4)); b=shade(im.filter(ImageFilter.GaussianBlur(2)),lambda x,y:.30)
    save565(a,'ui0.bin'); save565(b,'ui1.bin'); a.save(R+'/build/ui0.png'); b.save(R+'/build/ui1.png')
