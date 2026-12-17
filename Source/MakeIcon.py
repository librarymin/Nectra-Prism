from PIL import Image,ImageDraw
im=Image.new('RGBA',(512,512))
d=ImageDraw.Draw(im)
d.rounded_rectangle((0,0,511,511),110,'#111b2a')
for a,b,col,w in [((76,398),(233,85),'#72e8ce',27),((233,85),(420,398),'#9ab7ff',27),((76,398),(420,398),'#9ab7ff',27),((37,317),(466,171),'#edf4ff',21),((251,245),(467,260),'#72e8ce',19),((251,245),(466,346),'#cf95ff',18)]:
 d.line([a,b],col,w)
 for x,y in (a,b):d.ellipse((x-w//2,y-w//2,x+w//2,y+w//2),col)
im.save('Prism.ico',sizes=[(s,s) for s in (16,24,32,48,64,128,256)])
