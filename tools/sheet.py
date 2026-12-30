"""Contact sheet of a test's frames: python tools/sheet.py <out.png> <columns> <bmp or folder>...  (needs Pillow)"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

files = [f for a in sys.argv[3:] for f in (sorted(Path(a).glob('*.bmp')) if Path(a).is_dir() else [Path(a)])]
cols, w, h = int(sys.argv[2]), 400, 300
sheet = Image.new('RGB', (cols * w, (len(files) + cols - 1) // cols * h))
draw = ImageDraw.Draw(sheet)
for i, f in enumerate(files):
    x, y = i % cols * w, i // cols * h
    sheet.paste(Image.open(f).convert('RGB').resize((w, h)), (x, y))
    draw.text((x + 4, y + 2), f'{f.parent.parent.name}/{f.stem}', fill=(255, 255, 0), stroke_width=1, stroke_fill=(0, 0, 0))
sheet.save(sys.argv[1])
print(len(files), 'frames')
