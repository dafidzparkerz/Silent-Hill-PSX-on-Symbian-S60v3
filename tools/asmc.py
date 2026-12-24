# asmc.py: turns the MIPS inline assembly of a preprocessed C file into C (see src/gte.h for the helpers)
import re
NUM={**{'v%d'%i:str(2+i) for i in range(2)},**{'a%d'%i:str(4+i) for i in range(4)},**{'t%d'%i:str(8+i) for i in range(8)},**{'s%d'%i:str(16+i) for i in range(8)},'t8':'24','t9':'25','at':'1'}
SP=re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|\b(?:__asm__|__asm|asm)\b')
def close(t,i):                                     # t[i]=='(' -> index after the matching ')'
    d=0;n=len(t)
    while i<n:
        c=t[i]
        if c in'"\'':
            q=c;i+=1
            while t[i]!=q:i+=2 if t[i]=='\\' else 1
        elif c in'([{':d+=1
        elif c in')]}':
            d-=1
            if d==0:return i+1
        i+=1
    raise SystemExit('unbalanced')
def split(t,sep):
    o=[];d=0;b=0;i=0
    while i<len(t):
        c=t[i]
        if c in'"\'':
            q=c;i+=1
            while t[i]!=q:i+=2 if t[i]=='\\' else 1
        elif c in'([{':d+=1
        elif c in')]}':d-=1
        elif c==sep and d==0:o.append(t[b:i]);b=i+1
        i+=1
    o.append(t[b:]);return o
def strs(t):return ''.join(bytes(s[1:-1],'latin1').decode('unicode_escape') for s in re.findall(r'"(?:\\.|[^"\\])*"',t))
def ops(t):
    r=[]
    for o in split(t,','):
        o=re.sub(r'(?m)^#.*$','',o).strip()
        if not o:continue
        m=re.match(r'(?:\[\w+\]\s*)?("[^"]*")\s*\(',o)
        r.append((m.group(1)[1:-1],o[m.end()-1:].strip()))
    return r
UN=set()
def conv(body,ln,fn):
    p=split(body,':');tpl=strs(p[0]);outs=ops(p[1]) if len(p)>1 else [];ins=ops(p[2]) if len(p)>2 else []
    pre=[];post=[];code=[];val=[]
    for i,(c,e) in enumerate(outs):
        if 'm' in c:pre.append('char *m%d_ = (char *)&%s;'%(i,e));val.append(('m','m%d_'%i))
        else:
            tied=[x for x in ins if x[0]==str(i)]
            if '+' in c:tied=[(0,e)]
            pre.append('unsigned v%d_%s;'%(i,' = (unsigned)%s'%tied[0][1] if tied else ' = 0'))
            if tied and re.sub(r'\s','',tied[0][1])==re.sub(r'\s','',e) and not tpl.strip():pass
            else:post.append('%s = (__typeof__(%s))v%d_;'%(e,e,i))
            val.append(('r','v%d_'%i))
    for j,(c,e) in enumerate(ins):
        i=len(outs)+j
        if c.isdigit():val.append(val[int(c)]);continue
        if 'm' in c:pre.append('char *m%d_ = (char *)&%s;'%(i,e));val.append(('m','m%d_'%i))
        else:pre.append('unsigned v%d_ = (unsigned)%s;'%(i,e));val.append(('r','v%d_'%i))
    tpl=re.sub(r'%\[\w+\]',lambda m:(_ for _ in ()).throw(SystemExit('named operand '+tpl)),tpl)
    regs=set()
    def R(x):                                       # register operand -> C name
        x=x.strip()
        if x in('$0','$zero'):return '0'
        if x[0]=='%':return val[int(x[1:])][1]
        if re.match(r'-?(0x)?[0-9a-fA-F]+$',x):return x
        if x=='$31' or x=='$ra':return '0'
        x='$'+NUM.get(x[1:],x[1:]);regs.add(x[1:]);return 'r%s_'%x[1:]       # $t4 and $12 are the same one
    def A(x):                                       # memory operand -> (pointer, offset)
        x=x.strip()
        m=re.match(r'([^(]*)\((.*)\)$',x)
        if m:return '(char *)'+R(m.group(2)),eval(m.group(1) or '0')
        m=re.match(r'(?:(\d+)\s*\+\s*)?%(\d+)(?:\s*\+\s*(\d+))?$',x)
        k,v=val[int(m.group(2))];return v,int(m.group(1) or m.group(3) or 0)
    for l in re.split(r'[\n;]',tpl):
        l=re.sub(r'#.*','',l).strip();m=re.match(r'\.word\s+0x4[aAbB]([0-9a-fA-F]{6})$',l)
        if m:l='c2 0x%x'%(int(l.split()[1],16)&0x1ffffff)
        if not l or l[0]=='.' or l=='nop':continue
        m=re.match(r'(\S+)\s*(.*)$',l);op=m.group(1);a=[x.strip() for x in split(m.group(2),',')]
        if op=='c2':code.append('GTE_CMD(0x%07x);'%int(a[0],16))
        elif op=='mtc2':code.append('GTE_D%d(%s);'%(int(a[1][1:]),R(a[0])))
        elif op=='ctc2':code.append('GTE_C(%s, %s);'%(a[1][1:],R(a[0])))
        elif op=='mfc2':code.append('%s = GTE_RD%d();'%(R(a[0]),int(a[1][1:])))
        elif op=='cfc2':code.append('%s = GTE_RC(%s);'%(R(a[0]),a[1][1:]))
        elif op=='lwc2':b,o=A(a[1]);code.append('GTE_D%d(*(%s *)(%s + %d));'%(int(a[0][1:]),'gte_w' if int(a[0][1:])<6 else 'unsigned',b,o))   # corners may lie at addresses that are only even
        elif op=='swc2':b,o=A(a[1]);code.append('*(unsigned *)(%s + %d) = GTE_RD%d();'%(b,o,int(a[0][1:])))
        elif op in('lwl','lwr'):
            b,o=A(a[1]);r=R(a[0])
            if op=='lwl' and o==2 and b[0]=='(':code.append('%s = (%s & 255) | *(unsigned *)(%s) << 8;'%(r,r,b) if False else '%s = *(unsigned *)(%s) << 8;'%(r,b))
            else:code.append('%s = mips_%s(%s, %s + %d);'%(r,op,r,b,o))
        elif op in('swl','swr'):
            b,o=A(a[1])
            if op=='swl' and o==2 and b[0]=='(':code.append('{ unsigned *q_ = (unsigned *)(%s); *q_ = (*q_ & 0xff000000u) | %s >> 8; }'%(b,R(a[0])))
            else:code.append('mips_%s(%s, %s + %d);'%(op,R(a[0]),b,o))
        elif op=='div':a=a[-2:];code.append('mips_div(%s, %s);'%(R(a[0]),R(a[1])))
        elif op=='mult':code.append('mips_mult(%s, %s);'%(R(a[0]),R(a[1])))
        elif op=='multu':code.append('mips_multu(%s, %s);'%(R(a[0]),R(a[1])))
        elif op=='mflo':code.append('%s = mips_lo;'%R(a[0]))
        elif op=='mfhi':code.append('%s = mips_hi;'%R(a[0]))
        elif op in('sub','subu','add','addu','addi','addiu','and','or','xor','ori','andi'):code.append('%s = %s %s %s;'%(R(a[0]),R(a[1]),{'s':'-','a':'+','o':'|','x':'^'}[op[0]] if op[:3]!='and' else '&',R(a[2])))
        elif op in('sra','sll','srl'):code.append('%s = %s%s %s %s;'%(R(a[0]),'(int)' if op=='sra' else '',R(a[1]),'<<' if op=='sll' else '>>',R(a[2])))
        elif op in('move','li'):code.append('%s = %s;'%(R(a[0]),R(a[1])))
        elif op in('lhu','lh','lbu','lb'):b,o=A(a[1]);code.append('%s = *(%s *)(%s + %d);'%(R(a[0]),{'lhu':'unsigned short','lh':'short','lbu':'unsigned char','lb':'signed char'}[op],b,o))
        elif op in('sh','sb'):b,o=A(a[1]);code.append('*(%s *)(%s + %d) = %s;'%({'sh':'short','sb':'char'}[op],b,o,R(a[0])))
        elif op in('negu','neg'):code.append('%s = 0u - %s;'%(R(a[0]),R(a[1])))
        elif op=='lw':b,o=A(a[1]);code.append('%s = *(unsigned *)(%s + %d);'%(R(a[0]),b,o))
        elif op=='sw':b,o=A(a[1]);code.append('*(unsigned *)(%s + %d) = %s;'%(b,o,R(a[0])))
        else:UN.add(l+'   in '+fn);code.append('UNKNOWN_ASM;')
    if not code and not post:return '((void)0)'
    d=''.join('unsigned r%s_; '%r for r in sorted(regs))
    return 'do { '+d+' '.join(pre+code+post)+' } while (0)'
def run(t,fn):
    o=[];i=0;bs=set()
    while 1:
        m=SP.search(t,i)
        if not m:o.append(t[i:]);break
        if m.group()[0] in'"\'':o.append(t[i:m.end()]);i=m.end();continue
        j=m.end();k=re.compile(r'\s*(?:(?:__volatile__|volatile|__volatile)\s*)?\(').match(t,j)
        if not k:raise SystemExit('asm? '+t[j-20:j+40])
        e=close(t,k.end()-1);b=t[k.end():e-1];o.append(t[i:m.start()])
        if re.match(r'\s*("\$?\w+"\s*)$',b) and re.match(r'\s*"(\$|[atvs]\d")',b):pass                       # a register asked for
        elif re.match(r'\s*"\w+"\s*$',b):o.append(t[m.start():e])       # a name for the linker
        elif '.globl' in b or '.data' in b:                           # other names for places in a variable
            s=strs(b);bs|=set(re.findall(r'=\s*([A-Za-z_]\w*)',s));s=re.sub(r'\.half\b','.short',re.sub(r'\.word\b','.long',s));import json;o.append('__asm__(%s)'%json.dumps(s))
        elif '.extern' in b:
            i=e+len(re.match(r'\s*;?',t[e:]).group());continue
        else:o.append(re.sub(r'\s*\n\s*',' ',conv(b,0,fn)))
        o.append('\n'*t.count('\n',m.start(),e) if not o[-1].endswith('\\') else '');i=e
    r=''.join(o)
    k=[x for x in sorted(bs) if re.search(r'(?m)^(?:static|char|int|short|unsigned|struct|union|const|[A-Z]\w*)\b[^;{(=]*\b%s\b\s*(\[[^\]]*\]\s*)*[;=]'%x,r)]
    if k:r+='\nstatic void *const keep__[] __attribute__((used)) = { '+', '.join('(void *)&'+x for x in k)+' };\n'
    return r
