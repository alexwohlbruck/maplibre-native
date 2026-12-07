#!/usr/bin/env python3
# Writes the terrarium DEM the `landmarks/terrain-fill` render test stands Nathan's Famous on:
#   python3 scripts/parchment/landmark-terrain-fixture.py
# A gentle slope rising east, with the old building as lidar sees it: a 20 m block under the model, taller than its
# roof, which only the landmarks' ground fill takes away. Tiles z12 to z15 in metrics/integration/tiles/landmark-terrain
# and in metrics/cache-style.db, which the offline render tests read.
import math
import os
import sqlite3
from PIL import Image

LNG, LAT = -73.981459, 40.575224
OUT = os.path.join(os.path.dirname(__file__), '../../metrics/integration/tiles/landmark-terrain')
DB = os.path.join(os.path.dirname(__file__), '../../metrics/cache-style.db')
TEMPLATE = 'http://tiles/landmark-terrain/{z}-{x}-{y}.terrarium.png'
REACH = 900  # metres around the landmark that get tiles at z15


def height(lng, lat):
    east = (lng - LNG) * 111320 * math.cos(math.radians(LAT))
    south = -(lat - LAT) * 110574
    ground = 6 + 0.03 * east + 0.01 * south
    # The block lidar saw, eased over a metre at its edges
    inside = min(12 - abs(east), 14 - abs(south))
    return ground + 20 * min(max(inside, 0), 1)


def tile_of(lng, lat, z):
    n = 2 ** z
    y = math.log(math.tan(math.pi / 4 + math.radians(lat) / 2))
    return int((lng + 180) / 360 * n), int((1 - y / math.pi) / 2 * n)


def write(z, x, y):
    image = Image.new('RGB', (256, 256))
    pixels = image.load()
    n = 2 ** z
    for j in range(256):
        lat = math.degrees(math.atan(math.sinh(math.pi * (1 - 2 * (y + (j + 0.5) / 256) / n))))
        for i in range(256):
            lng = (x + (i + 0.5) / 256) / n * 360 - 180
            v = height(lng, lat) + 32768
            r = int(v // 256)
            g = int(v) % 256
            b = int((v - math.floor(v)) * 256)
            pixels[i, j] = (r, g, b)
    file = os.path.join(OUT, f'{z}-{x}-{y}.terrarium.png')
    image.save(file)
    with open(file, 'rb') as f:
        rows.append((TEMPLATE, z, x, y, f.read()))


os.makedirs(OUT, exist_ok=True)
rows = []
dlng = REACH / (111320 * math.cos(math.radians(LAT)))
dlat = REACH / 110574
for z in range(12, 16):
    x0, y0 = tile_of(LNG - dlng, LAT + dlat, z)
    x1, y1 = tile_of(LNG + dlng, LAT - dlat, z)
    for x in range(x0, x1 + 1):
        for y in range(y0, y1 + 1):
            write(z, x, y)
db = sqlite3.connect(DB)
db.execute('delete from tiles where url_template = ?', (TEMPLATE,))
db.executemany('insert into tiles (url_template, pixel_ratio, z, x, y, data, compressed, accessed) values (?, 1, ?, ?, ?, ?, 0, 1578084741)', rows)
db.commit()
print('wrote', len(os.listdir(OUT)), 'tiles to', os.path.normpath(OUT))
