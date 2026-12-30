"""Optional icon-authoring script. Pillow is only needed to regenerate the checked-in icon."""
from PIL import Image, ImageDraw

im = Image.new("RGBA", (512, 512))
d = ImageDraw.Draw(im)
d.rounded_rectangle((24, 24, 488, 488), radius=108, fill=(30, 99, 211, 255))
d.ellipse((111, 105, 279, 273), outline=(155, 207, 255, 255), width=25)
d.line([(195, 75), (195, 119)], fill=(155, 207, 255, 255), width=20)
d.line([(70, 189), (125, 189)], fill=(155, 207, 255, 255), width=20)
d.polygon([(174, 161), (399, 312), (302, 325), (347, 409), (290, 438), (246, 349), (194, 426)], fill=(255, 255, 255, 255))
im.save("Clickory.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
