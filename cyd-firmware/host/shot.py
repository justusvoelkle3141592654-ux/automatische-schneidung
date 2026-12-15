import sys, glob, os
from PIL import Image
for f in glob.glob('host/out/*.ppm'):
    im = Image.open(f); im = im.resize((640, 480), Image.NEAREST)
    im.save(f[:-4] + '.png'); os.remove(f)
