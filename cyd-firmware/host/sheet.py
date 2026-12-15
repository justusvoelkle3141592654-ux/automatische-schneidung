import sys
from PIL import Image
names = sys.argv[2:]; out = sys.argv[1]
ims = [Image.open(f'host/out/{n}.png').resize((320,240)) for n in names]
cols = 3; rows = (len(ims)+cols-1)//cols
sheet = Image.new('RGB', (cols*324, rows*244), (255,255,255))
for i, im in enumerate(ims): sheet.paste(im, ((i%cols)*324, (i//cols)*244))
sheet.save(f'host/out/{out}.png')
