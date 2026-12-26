from PIL import Image, ImageDraw
from pathlib import Path
import math
out = Path(__file__).resolve().parents[1] / "assets"
a = Image.new("RGBA", (1024, 1024))
d = ImageDraw.Draw(a)
d.rounded_rectangle((14,14,1010,1010), 221, fill="#10212b",outline="#23505b",width=16)
for i,h in enumerate([134,298,493,710,424,228,110]):
    x = 141 + i*112
    y = 480 + [100,50,5,0,37,66,87][i]
    d.rounded_rectangle((x,y-h/2,x+72,y+h/2),36, fill=["#44aea9","#4dc0bf","#60cfce","#88ede0","#62cddc","#50abc8","#528aaa"][i])
a=a.resize((256,256),Image.Resampling.LANCZOS)
a.save(out/"brand.png")
a.save(out/"Auralis.ico",sizes=[(16,16),(20,20),(24,24),(32,32),(40,40),(48,48),(64,64),(128,128),(256,256)])
