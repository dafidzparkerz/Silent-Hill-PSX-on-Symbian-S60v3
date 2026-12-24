#!/usr/bin/env python3
# stack.py: finds code that reaches from one local variable into its neighbour (the console's compiler laid the stack out in one way, ours does not).
# Looks at the compiler's intermediate code of every source file: places beyond the end of a local, a single local used as an array, too wide or too long accesses.
import sys,os,re,glob,subprocess,hashlib
from concurrent.futures import ProcessPoolExecutor
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');sys.path.insert(0,'tools');import build
P=2**31
def split(s):
    r=[];d=0;c=''
    for ch in s:
        if ch in'[{(<':d+=1
        if ch in']})>':d-=1
        if ch==','and d==0:r.append(c.strip());c=''
        else:c+=ch
    if c.strip():r.append(c.strip())
    return r
class T:
    def __init__(s,defs):s.d=defs;s.c={}
    def sa(s,t):
        t=t.strip()
        if t in s.c:return s.c[t]
        if t=='ptr' or t=='float':r=(4,4)
        elif re.fullmatch(r'i\d+',t):n=(int(t[1:])+7)//8;n=1 if n<=1 else 2 if n<=2 else 4 if n<=4 else 8;r=(n,min(n,4))
        elif t=='double':r=(8,4)
        elif t[0]=='[':m=re.match(r'\[(\d+) x (.*)\]$',t);a=s.sa(m[2]);r=(int(m[1])*a[0],a[1])
        elif t[0]=='%':r=s.sa(s.d[t])
        elif t[0]=='<' and t[1]=='{':r=(sum(s.sa(x)[0] for x in split(t[2:-2])),1)
        elif t[0]=='<':m=re.match(r'<(\d+) x (.*)>$',t);a=s.sa(m[2]);r=(int(m[1])*a[0],4)
        elif t[0]=='{':
            o=0;al=1
            for x in split(t[1:-1]):a=s.sa(x);o=(o+a[1]-1)//a[1]*a[1]+a[0];al=max(al,a[1])
            r=((o+al-1)//al*al,al)
        else:raise KeyError(t)
        s.c[t]=r;return r
    def field(s,t,i):
        while t[0]=='%':t=s.d[t]
        pk=t[0]=='<';o=0
        for k,x in enumerate(split(t[2:-2] if pk else t[1:-1])):
            a=s.sa(x)
            if not pk:o=(o+a[1]-1)//a[1]*a[1]
            if k==i:return o,x
            o+=a[0]
def work(a):
    p,f=a;out=[]
    F=[x for x in build.flags('pc') if x not in('-O1','-fstack-protector-all')]+['-O1','-fno-inline','-fno-unroll-loops','-gline-tables-only','-Isrc','-S','-emit-llvm','-o','-',f]
    e=subprocess.run(F,capture_output=True,text=True,encoding='utf-8',errors='replace')
    if e.returncode:return ['%s: %s'%(f,e.stderr[:200])]
    ir=e.stdout;ty=T(dict(re.findall(r'(?m)^(%\S+) = type (.*)$',ir)));loc=dict((k,int(v)) for k,v in re.findall(r'(?m)^(!\d+) = !DILocation\(line: (\d+)',ir))
    for m in re.finditer(r'(?ms)^define [^\n]*@([\w.$]+)\(.*?^}',ir):
        fn=m[1];b=m[0];al={};add={};off={}
        for x in re.finditer(r'(?m)^  (%\S+) = alloca (.*?), align',b):
            t=x[2];sz=ty.sa(t)[0];al[x[1]]=(sz,t);off[x[1]]=(x[1],0,0)
        for x in re.finditer(r'(?m)^  (%\S+) = (add|or|sub)(?: \w+)* i32 (%\S+), (-?\d+)',b):add[x[1]]=(x[3],int(x[4]) if x[2]!='sub' else -int(x[4]))
        def con(v):
            if re.fullmatch(r'-?\d+',v):return int(v),0
            k=0;n=0
            while v in add and n<9:v,c=add[v];k+=c;n+=1
            return k,1
        def say(v,l,w):
            q=re.search(r'!dbg (!\d+)',l);out.append('%s:%s %s: %s (%d bytes, %s) %s'%(f,loc.get(q[1],'?') if q else '?',fn,v,al[v][0],al[v][1],w))
        for _ in range(3):
            for x in re.finditer(r'(?m)^  (%\S+) = (getelementptr[^\n]*|phi ptr[^\n]*|select [^\n]*|bitcast[^\n]*)$',b):
                if x[1] in off:continue
                l=x[2]
                if l.startswith('getel'):
                    y=re.match(r'getelementptr(?: inbounds| nuw| nusw)* (.*?), !dbg|getelementptr(?: inbounds| nuw| nusw)* (.*)',l);A=split(y[1] or y[2])
                    q=re.search(r'ptr (%\S+)',A[1])
                    if not q or q[1] not in off:continue
                    r,c,v=off[q[1]];t=A[0];
                    for k,i in enumerate(A[2:]):
                        i=i.split()[-1]
                        if k==0:cc,vv=con(i);c+=cc*ty.sa(t)[0];v|=vv
                        else:
                            u=t
                            while u[0]=='%':u=ty.d[u]
                            if u[0]=='[':
                                mm=re.match(r'\[(\d+) x (.*)\]$',u);t=mm[2];cc,vv=con(i);c+=cc*ty.sa(t)[0];v|=vv
                            else:o,t=ty.field(u,int(i));c+=o
                    off[x[1]]=(r,c,v)
                    if v and '[' not in al[r][1] and 'x i8' not in al[r][1] and not (al[r][1][0]=='%' and '[' in str(ty.d.get(al[r][1]))):say(r,l,'used as an array, from %d'%c)
                    elif c>al[r][0] or (c<0 and not v) :say(r,l,'place %d%s'%(c,'+' if v else ''))
                    elif v and c>=al[r][0]:say(r,l,'place %d+'%c)
                elif l.startswith('phi'):
                    for q in re.findall(r'\[ (%\S+), ',l):
                        if q in off and '[' not in al[off[q][0]][1] and not al[off[q][0]][1][0]=='%':say(off[q][0],l,'walked over');break
        for x in re.finditer(r'(?m)^  (?:%\S+ = )?(load|store)(?: volatile)? ([^\n]*)$',b):
            y=re.match(r'(.*?), ptr (%[\w.]+)',x[2])
            if not y or y[2] not in off:continue
            t=y[1] if x[1]=='load' else re.match(r'(\{.*\}|<.*>|\[.*\]|\S+)',y[1])[1];r,c,v=off[y[2]]
            if c<0 or c+ty.sa(t)[0]>al[r][0]:say(r,x[2],'%s of %d at %d%s'%(x[1],ty.sa(t)[0],c,'+' if v else ''))
        for x in re.finditer(r'@llvm\.mem(\w+)\.\S+?\(([^\n]*)$',b):
            A=split(x[2].split('), !dbg')[0].split(') #')[0].rstrip(')'));n=re.fullmatch(r'i32 (\d+)',A[2])
            for z in A[:2]:
                q=re.search(r'(%[\w.]+)$',z)
                if n and q and q[1] in off and off[q[1]][1]+int(n[1])>al[off[q[1]][0]][0]:say(off[q[1]][0],x[2],'mem%s of %s at %d'%(x[1],n[1],off[q[1]][1]))
    return sorted(set(out))
if __name__=='__main__':
    js=[(p,f) for p in build.PROGS for f in sorted(glob.glob('build/pc/%s/*.i.c'%p)) if not sys.argv[1:] or re.search(sys.argv[1],f)];n=0
    with ProcessPoolExecutor(4) as ex:
        for r in ex.map(work,js,chunksize=4):
            for l in r:print(l);n+=1
    print(len(js),'files,',n,'places')
