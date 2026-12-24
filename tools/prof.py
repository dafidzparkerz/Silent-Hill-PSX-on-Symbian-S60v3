#!/usr/bin/env python3
# prof.py <prof.bin from the phone> [silenthill.map]: where the time went
import sys,struct,re,bisect
d=open(sys.argv[1],'rb').read();run,base,n,w=struct.unpack_from('<4I',d);c=struct.unpack_from('<8I',d,16);h=struct.unpack_from('<%dH'%(n*2),d,48)
sy=[]
for l in open(sys.argv[2] if len(sys.argv)>2 else 'dist/silenthill.map'):
    m=re.match(r'\s+0x([0-9a-f]+)\s+([A-Za-z_]\w*)(?:\(.*\))?\s*$',l)
    if m:sy.append((int(m[1],16),m[2]))
    else:
        m=re.match(r'\s*\.text(?:\.(\w+))?\s+0x([0-9a-f]+)\s+0x[0-9a-f]+\s+(\S+)',l)
        if m:sy.append((int(m[2],16),m[1] or m[3].split('/')[-1]))
sy.sort();ad=[a for a,_ in sy];link=next(a for a,s in sy if s=='gt_run')
print('3D width %d; %d looks: screen %.1f%%, sleeping %.1f%%, game %.1f%% (of which in the system %.1f%%)'%(w,c[0],100*c[1]/c[0],100*c[2]/c[0],100*(c[0]-c[1]-c[2])/c[0],100*c[3]/c[0]))
for t,o in(('in the game',0),('system calls, by caller',n)):
    f={}
    for i in range(n):
        if h[o+i]:
            a=base+i*16-run+link+8;k=bisect.bisect(ad,a)-1;f[sy[k][1]]=f.get(sy[k][1],0)+h[o+i]
    print(t)
    for k,v in sorted(f.items(),key=lambda x:-x[1])[:45]:print('  %5.1f%% %s'%(100*v/c[0],k))
