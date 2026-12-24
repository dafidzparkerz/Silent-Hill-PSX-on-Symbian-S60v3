# monkey.py seed place blanks: a script of random keys in one place of build/points.txt, armed and with a lamp
import sys,random
s,n,e=map(int,sys.argv[1:4]);r=random.Random(s*1000+n);p=open('build/points.txt').read().split('\n')[n-1].split()
o=['760 START','900 START','1100 START','1150 START','1200 START','1350 START','1450 go:%s:%s:%s:%s'%tuple(p[:4])];t=1500
for g in ('-1:0','32:9','160:1','192:200','161:1','193:60','162:1','194:60','224:1','225:1','132:1','128:1','133:1','134:1'):o.append('%d give:%s'%(t,g));t+=5
t=1720;o+=['%d START'%t,'%d SELECT'%(t+90),'%d X'%(t+180),'%d X'%(t+220),'%d CIR'%(t+300)];t+=380
while t<e:
    k=r.random()
    if k<.35:a,l='UP'+r.choice(['','+SQR','+SQR','+LEFT','+RIGHT']),r.randint(30,250)
    elif k<.45:a,l=r.choice(['LEFT','RIGHT','DOWN','L1','R1']),r.randint(10,70)
    elif k<.65:a,l='X',5
    elif k<.8:
        l=r.randint(60,200);o.append('%d R2 %d'%(t,l))
        for i in range(t+20,t+l,r.randint(12,40)):o.append('%d R2+X 6'%i)
        t+=l+5;continue
    elif k<.84:
        o.append('%d SELECT'%t)
        for i in range(6):t+=r.randint(20,60);o.append('%d %s'%(t,r.choice(['LEFT','RIGHT','X','X','CIR','DOWN','UP'])))
        o+=['%d CIR'%(t+40),'%d CIR'%(t+110)];t+=190;continue
    elif k<.87:o+=['%d TRI'%t,'%d TRI'%(t+90)];t+=150;continue
    elif k<.9:a,l='CIR',5
    elif k<.95:a,l='START',5;o.append('%d START 5'%(t+15));t+=10
    else:o.append('%d give:-1:0'%t);t+=5;continue
    o.append('%d %s %d'%(t,a,l));t+=l+r.randint(3,20)
o.append('%d shots %d'%(1700,(e-1700)//11));o.append('%d end'%e);print(';'.join(o))
