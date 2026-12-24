import sys,glob
from PIL import Image,ImageChops
# pairs.py out.png name...: the pictures of name.a and name.b, how many pixels differ
im=Image.new('RGB',(1200,300*len(sys.argv[2:])))
for j,n in enumerate(sys.argv[2:]):
    A,B=[sorted(glob.glob('build/run/%s.%s/s*.ppm'%(n,s)))[-6:] for s in 'ab'];o=[]
    for i in range(max(len(A),len(B))):
        for k,r in enumerate((A,B)):
            if i<len(r): im.paste(Image.open(r[i]).resize((200,150)),(i*200,(j*2+k)*150))
        if i<len(A) and i<len(B): d=ImageChops.difference(Image.open(A[i]),Image.open(B[i])).convert('L');o.append(sum(d.histogram()[1:]))
    print(n,'pixels that differ:',o)
im.save(sys.argv[1])
