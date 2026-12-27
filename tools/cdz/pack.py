#!/usr/bin/env python3
"""pack.py DISC.bin OUT.cdz : the disc in one packed file (format: src/cdz.h)"""
import os,struct,subprocess,sys,tempfile,zlib
from multiprocessing import Pool
B={'data':2048*16,'voice':2324*14,'map':4096}
def comp(a):
    path,at,n=a
    with open(path,'rb') as f: f.seek(at); d=f.read(n)
    best=None
    for strat in (zlib.Z_DEFAULT_STRATEGY,zlib.Z_FILTERED):
        c=zlib.compressobj(9,zlib.DEFLATED,-15,9,strat); z=c.compress(d)+c.flush()
        if best is None or len(z)<len(best): best=z
    return (0,best) if len(best)<len(d) else (1,d)
def main():
    here=os.path.dirname(os.path.abspath(__file__)); inp,out=sys.argv[1:3]; silent=0; a=os.path.getsize(inp)
    os.makedirs(here+'/../../build',exist_ok=True); split=here+'/../../build/split'
    subprocess.check_call(['gcc','-O2','-o',split,here+'/split.c'])
    with tempfile.TemporaryDirectory(dir=here+'/../../build') as T, Pool() as P, open(out+'.part','wb') as o:
        subprocess.check_call([split,inp,T]); n=os.path.getsize(T+'/map')//4; o.write(bytes(64))
        def table(name):
            size=os.path.getsize(T+'/'+name); jobs=[(T+'/'+name,i,B[name]) for i in range(0,size,B[name])]
            tab=[];start=o.tell()
            for st,z in P.imap(comp,jobs,16): tab.append(o.tell()|st<<31); o.write(z)
            tab.append(o.tell()); print('%-6s %6.1f -> %6.1f MB, %d blocks'%(name,size/1e6,(o.tell()-start)/1e6,len(jobs)),flush=True); return tab
        tabs={k:table(k) for k in ('map','data','voice')}; off={}
        for k in ('pal','raw'): off[k]=o.tell(); o.write(open(T+'/'+k,'rb').read())
        for k in tabs: off[k]=o.tell(); o.write(struct.pack('<%dI'%len(tabs[k]),*tabs[k]))
        end=o.tell(); assert end<1<<31
        h=[0x315a4443,n,os.path.getsize(T+'/pal')//12,len(tabs['data'])-1,len(tabs['voice'])-1,os.path.getsize(T+'/raw')//2352,off['pal'],off['map'],off['data'],off['voice'],off['raw'],silent,end,0,0,0]
        o.seek(0); o.write(struct.pack('<16I',*h))
    os.replace(out+'.part',out); print('%.1f MB -> %.1f MB (%.0f%%)'%(a/1e6,end/1e6,100*end/a))
main()
