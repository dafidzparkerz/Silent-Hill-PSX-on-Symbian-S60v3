#!/usr/bin/env python3
# ptrs.py: calls that hand over the address of a local variable of another (smaller) type than the function writes to
import sys,os,re,glob,subprocess
from concurrent.futures import ProcessPoolExecutor
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');sys.path.insert(0,'tools');import build
def work(a):
    p,f=a
    F=[x for x in build.flags('pc') if x!='-w' and not x.startswith('-Wno')]+['-Wno-everything','-Wuninitialized','-Wsometimes-uninitialized','-Wreturn-type','-Wconditional-uninitialized','-ferror-limit=0','-Wno-error','-Isrc','-fsyntax-only',f]
    e=subprocess.run(F,capture_output=True,text=True,encoding='utf-8',errors='replace').stderr;L=e.split('\n');o=[]
    for i,l in enumerate(L):
        m=re.match(r'(\S+?):(\d+):\d+: (warning|error): (.*?) \[',l)
        if m:o.append('%s:%s %s | %s'%(m[1].replace('build/gsrc/src/',''),m[2],re.sub(r"incompatible (\w+ to )?pointer (types|conversion) ",'',m[4]),L[i+1].split('|',1)[-1].strip()[:110] if i+1<len(L) else ''))
    return o
if __name__=='__main__':
    js=[(p,f) for p in build.PROGS for f in sorted(glob.glob('build/pc/%s/*.i.c'%p))];s=set()
    with ProcessPoolExecutor(4) as ex:
        for r in ex.map(work,js,chunksize=4):s|=set(r)
    print('\n'.join(sorted(s)));print(len(s))
