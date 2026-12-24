#!/usr/bin/env python3
# objc.py: the parts of the Sony libraries that only calculate (geometry, object drawing, sound registers) as C, made from the MIPS object files in ../decomp/lib.
# One C file per object in build/lib/. Nothing of it is kept in the repository.
import sys,os,re,struct
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');sys.path.insert(0,'tools')
from layout import Elf
L='../decomp/lib/'
SEL={'libpress':lambda f:f in('vlc','table'),'libgte':lambda f:f!='patchgte','libgs':lambda f:1,'libspu':lambda f:f not in('spu','s_ini','s_dcb','s_i'),'libgpu':lambda f:f not in('ktrans',)}
ONLY={'libgpu/sys':{'SetDrawArea','SetDrawEnv','SetDrawMode','SetDrawOffset','SetDrawStp','SetPriority','SetTexWindow'},'libgpu/ext':{'SetDefDispEnv','SetDefDrawEnv'}}
OWN=set()                                           # functions written by hand (src/*.c)
RN=lambda r:'0' if r==0 else 'r%d'%r
def conv(path,name):
    e=Elf(path);ti=([i for i,q in enumerate(e.sec) if q[10]=='.text']+[0])[0];q=e.sec[ti] if ti else [0]*11;T=struct.unpack_from('<%dI'%(q[5]//4),e.d,q[4]);rel=e.rel(ti) if ti else {};pre=name.replace('/','_')+'_'
    secname={i:pre+x[10].replace('.','') for i,x in enumerate(e.sec) if x[10] in('.rdata','.data','.bss','.sdata','.sbss','.rodata')}
    fn={}
    for n,v,z,inf,sh in e.syms:
        if ti and sh==ti and n and inf&15!=3 and not n.startswith('$') and n[0]!='.' and (inf>>4 or inf&15==2 or name=='libkmath/libkmath'):fn.setdefault(v,n)
    def symn(sy):                                   # symbol -> (C name, what)
        n,v,z,inf,sh=sy
        if inf&15==3:return ('T' if sh==ti else secname[sh]),v
        if sh==ti:return 'T',v
        if sh and sh<0xff00 and not inf>>4:return secname[sh],v          # a local name
        return n,0
    def jt(o):                                      # target of a jump at o
        w=T[o//4];a=(w&0x3ffffff)<<2
        if o in rel:
            n,v=symn(rel[o][1])
            return (n,a+v) if n=='T' else (n,None)
        return 'T',a
    labs=[]                                         # places in the text that the data points to
    for i,x in enumerate(e.sec):
        if i in secname:
            for o,(t,sy) in e.rel(i).items():
                n,v=symn(sy)
                if n=='T':labs.append(v+struct.unpack_from('<I',e.d,x[4]+o)[0])
    for o in range(0,q[5],4):
        w=T[o//4]
        if w>>26==3:
            n,a=jt(o)
            if n=='T' and a not in fn:fn[a]=pre+'f%x'%a
    st=sorted(fn);end={s:(st+[q[5]])[i+1] for i,s in enumerate(st)};ext={};datas=set();out=[];want=ONLY.get(name)
    if want is not None:                            # only some, and what they call
        todo=[a for a in st if fn[a] in want];keep=set()
        while todo:
            a=todo.pop()
            if a in keep:continue
            keep.add(a)
            for o in range(a,end[a],4):
                if T[o//4]>>26==3 and jt(o)[0]=='T':todo.append(jt(o)[1])
    else:keep=set(a for a in st if fn[a] not in OWN)
    def func(s):
        en=end[s];tg=set();sp=0;margs=0;B=[]
        while en>s and T[en//4-1]==0 and en-8>=s and T[en//4-2]==0:en-=4
        for o in range(s,en,4):
            w=T[o//4];op=w>>26;rs=w>>21&31;rt=w>>16&31;im=((w&0xffff)^0x8000)-0x8000
            if op==9 and rs==29 and rt==29 and im<0:sp+=-im
            if op in(4,5,6,7) or op==1:tg.add(o+4+im*4)
            if op==2 and jt(o)[0]=='T' and s<=jt(o)[1]<en:tg.add(jt(o)[1])
        for o in range(s,en,4):
            w=T[o//4];op=w>>26;rs=w>>21&31;im=((w&0xffff)^0x8000)-0x8000
            if op>=32 and rs==29 and im>=sp+16:margs=max(margs,(im-sp-16)//4+1)
        jl=sorted(x for x in set(labs) if s<=x<en and x not in fn) if any((T[o//4]&0xfc1fffff)==8 and (T[o//4]>>21&31)!=31 for o in range(s,en,4)) else []
        tg|=set(jl)
        ds={o+4 for o in range(s,en,4) if T[o//4]>>26 in(1,2,3,4,5,6,7) or T[o//4]>>26==0 and T[o//4]&63 in(8,9)};dt=sorted(tg&ds);tg|={x+4 for x in dt}      # places reached by a branch that follow another branch
        def ref(o,im):                              # low half with its relocation
            if o in rel and rel[o][0]==6:return im
            if o in rel:raise SystemExit('%s: relocation %d at %x'%(name,rel[o][0],o))
            return im
        def ins(o):                                 # one plain instruction
            w=T[o//4];op=w>>26;rs=w>>21&31;rt=w>>16&31;rd=w>>11&31;sh=w>>6&31;fu=w&63;im=((w&0xffff)^0x8000)-0x8000;a,b,d=RN(rs),RN(rt),RN(rd)
            if w==0:return ''
            if op==0:
                if fu in(0,2,3,4,6,7,16,18,32,33,34,35,36,37,38,39,42,43) and rd==0:return ''
                S={33:'+',32:'+',35:'-',34:'-',36:'&',37:'|',38:'^'}
                if fu in S:return '%s = %s %s %s;'%(d,a,S[fu],b)
                if fu==39:return '%s = ~(%s | %s);'%(d,a,b)
                if fu==0:return '%s = %s << %d;'%(d,b,sh)
                if fu==2:return '%s = (unsigned)%s >> %d;'%(d,b,sh)
                if fu==3:return '%s = (int)%s >> %d;'%(d,b,sh)
                if fu==4:return '%s = %s << (%s & 31);'%(d,b,a)
                if fu==6:return '%s = (unsigned)%s >> (%s & 31);'%(d,b,a)
                if fu==7:return '%s = (int)%s >> (%s & 31);'%(d,b,a)
                if fu==42:return '%s = (int)%s < (int)%s;'%(d,a,b)
                if fu==43:return '%s = (unsigned)%s < (unsigned)%s;'%(d,a,b)
                if fu==24:return '{ long long p_ = (long long)(int)%s * (int)%s; lo = (unsigned)p_; hi = (unsigned)(p_ >> 32); }'%(a,b)
                if fu==25:return '{ unsigned long long p_ = (unsigned long long)(unsigned)%s * (unsigned)%s; lo = (unsigned)p_; hi = (unsigned)(p_ >> 32); }'%(a,b)
                if fu==26:return '{ mips_div(%s, %s); lo = mips_lo; hi = mips_hi; }'%(a,b)
                if fu==27:return 'if (%s) { lo = (unsigned)%s / (unsigned)%s; hi = (unsigned)%s %% (unsigned)%s; } else { lo = ~0u; hi = %s; }'%(b,a,b,a,b,a)
                if fu==16:return '%s = hi;'%d
                if fu==18:return '%s = lo;'%d
                if fu==17:return 'hi = %s;'%a
                if fu==19:return 'lo = %s;'%a
                if fu==13:return ';'
            if op==15:
                if o in rel:
                    n,v=symn(rel[o][1])
                    if n=='T':
                        t=(w&0xffff)<<16;lo=[x for x in range(o+4,en,4) if x in rel and rel[x][0]==6 and symn(rel[x][1])[0]=='T'][0];t+=v+(((T[lo//4]&0xffff)^0x8000)-0x8000)
                        if t not in fn:raise SystemExit('%s: address of text %x'%(name,t))
                        return '%s = (unsigned)%s - %d;'%(b,fn[t],((T[lo//4]&0xffff)^0x8000)-0x8000)
                    datas.add(n);return '%s = (unsigned)%s + 0x%x;'%(b,n,((w&0xffff)<<16)+v)
                return '%s = 0x%xu;'%(b,(w&0xffff)<<16) if rt else ''
            if op in(8,9):return '%s = %s + %d;'%(b,a,ref(o,im)) if rt else ''
            if op in(10,11):return '%s = (%s)%s < (%s)%d;'%(b,*(('int',a,'int') if op==10 else ('unsigned',a,'unsigned')),im)
            if op in(12,13,14):return '%s = %s %s 0x%x;'%(b,a,{12:'&',13:'|',14:'^'}[op],w&0xffff)
            ad='(%s + %d)'%(a,ref(o,im)) if op>=32 else ''
            LD={32:'signed char',33:'short',35:'unsigned',36:'unsigned char',37:'unsigned short'}
            if op in LD:return '%s = *(%s *)%s;'%(b,LD[op],ad) if rt else ''
            if op in(40,41,43):return '*(%s *)%s = %s;'%({40:'char',41:'short',43:'unsigned'}[op],ad,b)
            if op in(34,38):return '%s = mips_%s(%s, (char *)%s);'%(b,'lwl' if op==34 else 'lwr',b,ad)
            if op in(42,46):return 'mips_%s(%s, (char *)%s);'%('swl' if op==42 else 'swr',b,ad)
            if op==50:return 'GTE_D%d(*(unsigned *)%s);'%(rt,ad)
            if op==58:return '*(unsigned *)%s = GTE_RD%d();'%(ad,rt)
            if op==16:return '%s = 0;'%b if rs==0 and rt else ''
            if op==18:
                if rs&16:return 'GTE_CMD(0x%07x);'%(w&0x1ffffff)
                if rs==0:return '%s = GTE_RD%d();'%(b,rd)
                if rs==2:return '%s = GTE_RC(%d);'%(b,rd)
                if rs==4:return 'GTE_D%d(%s);'%(rd,b)
                if rs==6:return 'GTE_C(%d, %s);'%(rd,b)
            raise SystemExit('%s: instruction %08x at %x'%(name,w,o))
        ret='return r2;';o=s;done=False
        ca=lambda:'r4, r5, r6, r7'+(', *(unsigned *)(r29 + 16), *(unsigned *)(r29 + 20), *(unsigned *)(r29 + 24), *(unsigned *)(r29 + 28), *(unsigned *)(r29 + 32), *(unsigned *)(r29 + 36)' if sp>=32 else '')
        def slot(x):
            if x in tg:raise_=1
            return ins(x)
        while o<en:
            w=T[o//4];op=w>>26;rs=w>>21&31;rt=w>>16&31;rd=w>>11&31;im=((w&0xffff)^0x8000)-0x8000;a,b=RN(rs),RN(rt)
            if o in tg:B.append('L%x:;'%o);done=False
            if op==0 and w&63==8:
                if rs==31:B.append(slot(o+4)+' '+ret)
                else:B.append('{ unsigned t_ = %s; %s switch (t_) { %s } } return 0;'%(a,slot(o+4),' '.join('case 0x%x: goto L%x;'%(x+1,x) for x in jl)))
                o+=8;done=True;continue
            if op==0 and w&63==9:B.append('{ unsigned t_ = %s; %s r2 = ((unsigned (*)())t_)(%s); }'%(a,slot(o+4),ca()));o+=8;continue
            if op==2 or op==3:
                n,t=jt(o);c=fn.get(t) if n=='T' else n
                if op==2 and n=='T' and s<=t<en:B.append(slot(o+4)+' goto L%x;'%t);done=True
                else:
                    if not c:raise SystemExit('%s: jump to %x'%(name,t))
                    if n!='T':ext[n]=1
                    B.append('%s r2 = %s(%s);%s'%(slot(o+4),c,ca(),' return r2;' if op==2 else ''));done=op==2
                o+=8;continue
            if op in(4,5,6,7) or op==1:
                c={4:'%s == %s'%(a,b),5:'%s != %s'%(a,b),6:'(int)%s <= 0'%a,7:'(int)%s > 0'%a,1:'(int)%s %s 0'%(a,'>=' if rt&1 else '<')}[op];t=o+4+im*4
                if op==1 and rt&16:raise SystemExit('bal')
                if op==4 and rs==rt:B.append(slot(o+4)+' goto L%x;'%t);done=True
                elif not(s<=t<en):raise SystemExit('%s: branch out of %s to %x'%(name,fn[s],t))
                elif slot(o+4)=='':B.append('if (%s) goto L%x;'%(c,t))
                else:B.append('{ int c_ = %s; %s if (c_) goto L%x; }'%(c,slot(o+4),t))
                o+=8;continue
            x=ins(o)
            if x:B.append(x);done=False
            o+=4
        if not done:
            nx=[x for x in st if x>=en]
            B.append('return %s(r4, r5, r6, r7);'%fn[nx[0]] if nx and nx[0]==end[s] else ret)
        for x in dt:B.append('L%x: %s goto L%x;'%(x,ins(x),x+4))
        b='\n\t'.join(x for x in B if x);regs=sorted(set(int(x) for x in re.findall(r'\br(\d+)\b',b))|{2});par=['unsigned r4','unsigned r5','unsigned r6','unsigned r7']+['unsigned a%d'%i for i in range(margs)]
        dec=[]
        if 29 in regs:dec.append('unsigned stk_[%d] __attribute__((aligned(8)));'%((sp+16+margs*4+24)//4+2));r29=' = (unsigned)stk_ + %d'%sp
        dec.append('unsigned hi, lo'+''.join(', r%d%s'%(r,r29 if r==29 else ' = 0') for r in regs if r not in(4,5,6,7))+';')
        for i in range(margs):dec.append('stk_[%d] = a%d;'%((sp+16)//4+i,i))
        return 'unsigned %s(%s) {\n\t%s\n\t%s\n}\n'%(fn[s],', '.join(par),' '.join(dec),b)
    code=''.join(func(s) for s in st if s in keep)
    # data sections as assembler text
    A=[];need=set(re.findall(r'\b%s(?:rdata|data|bss|sdata|sbss|rodata)\b'%pre,code))
    glob_={}
    for n,v,z,inf,sh in e.syms:
        if sh in secname and n and inf&15!=3:glob_.setdefault(sh,{}).setdefault(v,[]).append((n,inf>>4))
        if sh in(0xfff2,0xff03) or (sh==0xff00):A.append('.bss\n.balign 4\n.globl %s\n%s: .space %d\n'%(n,n,z))
    for i,x in enumerate(e.sec):
        if i not in secname or not x[5]:continue
        G=glob_.get(i,{})
        if secname[i] not in need and not any(g for l in G.values() for _,g in l):continue
        A.append('.data\n.balign 8\n.globl %s\n%s:\n'%(secname[i],secname[i]));r=e.rel(i);o=0;d=None if x[1]==8 else e.d[x[4]:x[4]+x[5]]
        while o<x[5]:
            for n,g in G.get(o,[]):
                if g:A.append('.globl %s\n%s:\n'%(n,n))
            if o in r:
                n,v=symn(r[o][1]);k=v+struct.unpack_from('<I',d,o)[0]
                if n=='T':A.append('.long %s\n'%(fn[k] if k in fn and k in keep else '0x%x'%(k+1) if k not in fn else '0'))
                else:A.append('.long %s+%d\n'%(n,k))
                o+=4;continue
            nx=min([y for y in list(r)+list(G) if y>o]+[x[5]]);A.append('.space %d\n'%(nx-o) if d is None else '.byte %s\n'%','.join(str(c) for c in d[o:nx]));o=nx
    H='#include "gte.h"\n'+''.join('extern unsigned char %s[];\n'%n for n in sorted(datas))+''.join('unsigned %s();\n'%n for n in sorted(set(ext)|{fn[s] for s in keep}) if n not in datas)
    if A:H+='__asm__(\n'+''.join('"%s\\n"\n'%l for l in ''.join(A).split('\n') if l)+'".text\\n");\n'
    return H+code
if __name__=='__main__':
    OWN|=set(re.findall(r'(?m)^/\* OWN: (.*?) \*/',''.join(open('src/'+f).read() for f in os.listdir('src') if f.endswith('.c'))) and ' '.join(re.findall(r'(?m)^/\* OWN: (.*?) \*/',''.join(open('src/'+f).read() for f in os.listdir('src') if f.endswith('.c')))).split())
    os.makedirs('build/lib',exist_ok=True);n=0
    L2=[(d+'/'+f[:-2],L+d+'/'+f) for d in SEL for f in sorted(os.listdir(L+d)) if f.endswith('.o') and SEL[d](f[:-2])]+[('libkmath/libkmath','../ref/build/USA/src/bodyprog/libkmath/libkmath.s.o')]
    for nm,p in L2:
        try:t=conv(p,nm)
        except SystemExit as x:print('failed:',x);continue
        o='build/lib/%s.c'%nm.replace('/','_');n+=1
        if not os.path.exists(o) or open(o).read()!=t:open(o,'w').write(t)
    print(n,'library objects as C')
