# sheet.py out.png shot n1 n2: one picture (the shot-th) of every place in build/run/maps, 6 across, half size
import sys,glob
from PIL import Image,ImageDraw
N=[n for n in range(int(sys.argv[3]),int(sys.argv[4])+1)];im=Image.new('RGB',(6*216,((len(N)+5)//6)*162));P=open('build/points.txt').read().split('\n')
for i,n in enumerate(N):
    f=sorted(glob.glob('build/run/maps/p%d/s*.ppm'%n));k=int(sys.argv[2])
    if len(f)>k:im.paste(Image.open(f[k]).resize((213,160)),(i%6*216,i//6*162))
    ImageDraw.Draw(im).text((i%6*216+2,i//6*162),'%d %s'%(n,P[n-1].split()[4]),fill=(255,255,0))
im.save(sys.argv[1])
