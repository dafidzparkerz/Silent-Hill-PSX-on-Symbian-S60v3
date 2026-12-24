import sys,struct,subprocess
# stptr.py elf slotfile...: which words of a state are taken for addresses of code: in the parts that are moved (must all be starts of functions or places in constants), and in the raw parts (must be none that is the start of a function)
elf=sys.argv[1];sy={};fn=set()
for l in subprocess.run('. ~/symbian/env.sh; arm-none-symbianelf-nm '+elf,shell=True,capture_output=True,text=True).stdout.splitlines():
    p=l.split()
    if len(p)==3: sy[p[2]]=int(p[0],16); fn|={int(p[0],16)} if p[1] in 'tT' else set()
P=[('st_d0','st_d1',0),('st_b0','st_r0',0),('st_r0','st_r1',1),('g_ram',0xc9000,0),(0xc9000,0x200000,1),(0x200000,'g_ramEnd',0)]
def lz(s,cap):
    o=bytearray();i=0
    while i<len(s):
        t=s[i];i+=1;l=t>>4;m=t&15
        if l==15:
            while 1:
                c=s[i];i+=1;l+=c
                if c!=255:break
        o+=s[i:i+l];i+=l
        if i>=len(s):break
        d=s[i]|s[i+1]<<8;i+=2
        if m==15:
            while 1:
                c=s[i];i+=1;m+=c
                if c!=255:break
        m+=4
        for _ in range(m):o.append(o[-d])
    assert len(o)==cap;return o
names=sorted((v,k) for k,v in sy.items())
import bisect
def nm(a):
    i=bisect.bisect_right(names,(a,'~'))-1;return '%s+%x'%(names[i][1],a-names[i][0])
c0,c1=sy['st_c0'],sy['st_c1']
for f in sys.argv[2:]:
    d=open(f,'rb').read();h=struct.unpack_from('<8I',d);at=32+20+64*48*2+12;end=at+h[6]
    def chunk():
        global_=None
    def rd(n):
        global at_
        o=bytearray()
        while len(o)<n:
            r,k=struct.unpack_from('<2I',d,at_);o+=lz(d[at_+16:at_+16+k],r);at_+=16+((k+15)&~15)
        return o
    at_=at;rd(16);G=sy['g_ram'];A=lambda x:sy[x] if isinstance(x,str) else G+x;tot=[0,0];odd=[]
    for a,b,raw in P:
        a,b=A(a),A(b);o=rd(b-a);w=struct.unpack('<%dI'%(len(o)//4),o[:len(o)//4*4])
        for i,v in enumerate(w):
            if c0<=v<c1:
                isf=v in fn
                if raw: 
                    tot[1]+=1
                    if isf: odd.append(('RAW',nm(a+i*4),nm(v)))
                else:
                    tot[0]+=1
                    if not isf: odd.append(('moved',nm(a+i*4),nm(v)))
    print(f,'moved words %d, words in range in raw parts %d; to look at: %d'%(tot[0],tot[1],len(odd)))
    for x in [x for x in odd if 'libkmath_rodata' not in x[1] and 'msc02' not in x[1]]:print('  ',*x)
