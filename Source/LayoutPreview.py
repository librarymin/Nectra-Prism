from PIL import Image,ImageDraw,ImageFont
import sys,functools
fontfile=functools.lru_cache(64)(ImageFont.truetype)
im=Image.new('RGB',tuple(map(int,sys.argv[2:4])) if len(sys.argv)>=4 else (1240,790));d=ImageDraw.Draw(im)
def rgb(n):return '#%06x'%n
for l in open('screen.txt'):
 a=l.rstrip().split(' ',9);t=a.pop(0);x,y,w,h=map(int,a[:4]);a=a[4:]
 if t=='i':im.paste(Image.frombytes('RGB',(w,h),open('overview.bin','rb').read(),'raw','BGRX'),(x,y))
 if t=='l':d.line((x,y,w,h),rgb(int(a[0])),int(a[1]))
 if t=='b' and w>0 and h>0:d.rounded_rectangle((x,y,x+w-1,y+h-1),int(a[1]),rgb(int(a[0])))
 if t=='t':
  sz,col,wt,al=map(int,a[:4]);s=a[4] if len(a)>4 else ''
  font=fontfile('/usr/share/fonts/opentype/noto/NotoSansCJK-'+('Bold' if wt else 'Regular')+'.ttc',sz,index=1)
  if font.getlength(s)>w:print('CHECK',s,w,font.getlength(s))
  d.text((x+[0,w/2,w][al],y+h/2-1),s,rgb(col),font,anchor=['lm','mm','rm'][al])
im.save(sys.argv[1])
