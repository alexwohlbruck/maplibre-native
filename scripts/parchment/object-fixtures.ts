// Writes the synthetic 3D object render-test fixtures and puts them in metrics/cache-style.db:
//   bun scripts/parchment/object-fixtures.ts
// - z16 `detail` tiles of a street and a park: street trees of every family, a tree row, sport props, a signal and a
//   level crossing, and the street and park outlines to stand them on;
// - z17 `furniture` tiles of the street's benches, lamps, bins, bollards, racks, a fountain and a billboard;
// - terrarium DEM tiles, z10 to z14, of a slope rising 30 m across the park;
// - the web app's model pack, as `http://models/objects.pack` and as metrics/integration/models/objects.pack for the
//   web reference renderer.
// Needs Parchment's web app (`PARCHMENT_WEB`, default ../parchment/web) for geojson-vt, vt-pbf and the pack.
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'

const root = path.resolve(import.meta.dir, '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const geojsonvt = (await import(path.join(web, 'node_modules/geojson-vt/src/index.js'))).default
const vtpbf = (await import(path.join(web, 'node_modules/vt-pbf/index.js'))).default
const out = path.join(root, 'metrics/integration/tiles/parchment-objects')
const db = path.join(root, 'metrics/cache-style.db')
fs.mkdirSync(out, { recursive: true })

type Feature = { type: 'Feature'; id?: number; properties: Record<string, any>; geometry: any }
const metresLat = 1 / 111320
const metresLng = 1 / (111320 * Math.cos((40.73 * Math.PI) / 180))
const at = (east: number, north: number, [lng, lat] = STREET): [number, number] => [lng + east * metresLng, lat + north * metresLat]
const point = (properties: Record<string, any>, coordinates: [number, number], id?: number): Feature =>
  ({ type: 'Feature', id, properties, geometry: { type: 'Point', coordinates } })
const line = (properties: Record<string, any>, coordinates: Array<[number, number]>): Feature =>
  ({ type: 'Feature', properties, geometry: { type: 'LineString', coordinates } })
const polygon = (properties: Record<string, any>, ring: Array<[number, number]>): Feature =>
  ({ type: 'Feature', properties, geometry: { type: 'Polygon', coordinates: [[...ring, ring[0]]] } })

/** The street runs east-west through here; the park lies north of it. */
const STREET: [number, number] = [-73.99, 40.73]
const PARK: [number, number] = at(0, 70)

// --- The street: lamps, benches, bins, bollards, racks, a fountain, a billboard, and trees between them.
const furniture: Feature[] = []
let next = 1000
const add = (kind: string, east: number, north: number, extra: Record<string, any> = {}) =>
  furniture.push(point({ kind, id: `node/${next}`, ...extra }, at(east, north), next++))
for (let east = -90; east <= 90; east += 22) {
  add('street_lamp', east, 9)
  add('street_lamp', east + 11, -9)
}
for (const east of [-50, -8, 34]) {
  add('bench', east, 7.5, { direction: 180 })
  add('waste_basket', east + 2.2, 7.6)
  add('bench', east + 14, -7.5, { direction: 'N' })
}
add('recycling', 60, 7.6)
add('waste_disposal', -70, -7.6)
for (let k = 0; k < 6; k++) add('bollard', -95 + k * 1.6, -6)
for (const east of [12, 15, 18]) add('bicycle_parking', east, -7.2)
add('drinking_water', 22, 8)
add('fountain', 0, 26)
add('fountain_jet', 0, 26)
add('billboard', 70, 24, { direction: 200 })
add('picnic_table', -30, 30, { direction: 90 })
add('bench', 40, 30, { direction: 'SE' })

const trees: Feature[] = []
const tree = (properties: Record<string, any>, coordinates: [number, number]) =>
  trees.push(point({ id: `node/${next}`, ...properties }, coordinates, next++))
for (let east = -80; east <= 80; east += 16) {
  tree({ denotation: 'street', genus: 'Platanus' }, at(east + 5, 11))
  tree({ denotation: 'street', leaf_type: 'broadleaved' }, at(east - 3, -11))
}

// --- The park: one of each family, tagged sizes, a row along its path.
const families: Array<Record<string, any>> = [
  { genus: 'Quercus' }, { genus: 'Pinus', height: 18 }, { genus: 'Prunus' }, { genus: 'Washingtonia' },
  { genus: 'Phoenix' }, { genus: 'Picea', est_height: 14 }, { leaf_type: 'needleleaved' }, { leaf_type: 'palm' },
  { circumference: 1.4 }, { diameter_crown: 12 }, {}, { species: 'Acer rubrum' },
]
families.forEach((properties, i) => {
  const [col, row] = [i % 4, Math.floor(i / 4)]
  tree(properties, at(-45 + col * 30, -25 + row * 25, PARK))
})
// Inside one z18 tile: above the source's maxzoom the web reads a row from the overzoomed tile it meets first.
const rows = [line({ id: 'way/77', natural: 'tree_row' }, [at(10, 45, PARK), at(80, 45, PARK)])]

// --- Sport props on a court in the park's east end, and a signal and crossing on the street.
const sports = [
  point({ kind: 'tennis-net', direction: 90, width: 12.8 }, at(110, 0, PARK)),
  point({ kind: 'basketball-hoop', direction: 0 }, at(110, -30, PARK)),
  point({ kind: 'basketball-hoop', direction: 180 }, at(110, 30, PARK)),
  point({ kind: 'soccer-goal', direction: 270, width: 7.3 }, at(150, 0, PARK)),
  point({ kind: 'football-goalpost', direction: 90 }, at(170, 0, PARK)),
  point({ kind: 'pickleball-net', direction: 90, width: 6.1 }, at(130, -40, PARK)),
]
// --- Golf: a green with its pin, and an L-shaped green without one, south-east of the courts.
const golf = [
  { ...polygon({ kind: 'green' }, [at(120, -70, PARK), at(150, -70, PARK), at(150, -50, PARK), at(120, -50, PARK)]), id: 8001 },
  point({ kind: 'pin' }, at(140, -58, PARK), 8002),
  { ...polygon({ kind: 'green' }, [at(165, -75, PARK), at(200, -75, PARK), at(200, -68, PARK), at(172, -68, PARK), at(172, -45, PARK), at(165, -45, PARK)]), id: 8003 },
]
const glyphs = [
  point({ glyph: 'signal-2', direction: 90 }, at(-100, -6)),
  point({ glyph: 'signal-3', direction: 270 }, at(100, 6)),
  point({ glyph: 'crossing-gate-2', direction: 0 }, at(-120, 7)),
  point({ glyph: 'crossbuck', direction: 180 }, at(-120, -7)),
  point({ glyph: 'crossing-lights', direction: 0 }, at(-124, 7)),
]

// --- A wood 400 m south of the street, with a path, a lane, a house, a pond and a pitch in it, and beside it scrub,
// a garden of shrubs and flower beds, a solar farm, and the lines: fences, walls, hedges, a guard rail, catenary and
// power lines.
const WOOD: [number, number] = at(0, -400)
const w = (east: number, north: number) => at(east, north, WOOD)
const box = (properties: Record<string, any>, e0: number, n0: number, e1: number, n1: number, id?: number): Feature =>
  ({ ...polygon(properties, [w(e0, n0), w(e1, n0), w(e1, n1), w(e0, n1)]), id })
const basemap = {
  landcover: [box({ class: 'wood' }, -150, -100, 150, 100, 5001)],
  transportation: [
    line({ class: 'path' }, [w(-160, -10), w(-40, 5), w(60, -20), w(160, 0)]),
    line({ class: 'minor' }, [w(-160, 110), w(160, 110)]),
  ],
  building: [box({}, 40, 40, 62, 55)],
  water: [box({}, -90, 30, -50, 60)],
  landuse: [box({ class: 'pitch' }, -20, -80, 30, -50)],
}
const woods = [box({ leaf_type: 'mixed' }, -150, -100, 150, 100, 5001)]
const objectAreas = [
  box({ kind: 'scrub' }, -260, -60, -180, 0),
  box({ kind: 'shrubbery', shape: 'box' }, -250, 30, -200, 33),
  box({ kind: 'shrubbery' }, -250, 40, -230, 52),
  box({ kind: 'flowerbed' }, -220, 40, -208, 46),
  point({ kind: 'shrub' }, w(-195, 45)),
  point({ kind: 'shrub' }, w(-190, 38)),
  box({ kind: 'solar' }, 190, -60, 300, 10),
]
const parking = [box({}, 200, 30, 240, 50)]
const objectLines = [
  line({ kind: 'fence' }, [w(-150, -104), w(-60, -104), w(-20, -112), w(60, -104)]),
  line({ kind: 'wall', height: 2.4 }, [w(-150, 104), w(-20, 104)]),
  line({ kind: 'hedge' }, [w(0, 104), w(120, 104)]),
  line({ kind: 'guard_rail' }, [w(-160, 115), w(160, 115)]),
  line({ kind: 'catenary' }, [w(-200, 160), w(250, 160)]),
  { ...line({ kind: 'power_line' }, [w(-400, -200), w(-100, -170), w(250, -180), w(500, -150)]), id: 7001 },
  { ...line({ kind: 'power_minor_line' }, [w(-250, 140), w(-180, 142), w(-110, 140), w(-40, 142)]), id: 7002 },
]

const ground = {
  street: [polygon({ class: 'street' }, [at(-140, -6), at(140, -6), at(140, 6), at(-140, 6)])],
  sidewalk: [polygon({ class: 'sidewalk' }, [at(-140, -12), at(140, -12), at(140, 12), at(-140, 12)])],
  park: [polygon({ class: 'park' }, [at(-90, -45, PARK), at(190, -45, PARK), at(190, 60, PARK), at(-90, 60, PARK)])],
}

function tile(layers: Record<string, Feature[]>, z: number, x: number, y: number): Uint8Array {
  const pieces: Record<string, any> = {}
  for (const [name, features] of Object.entries(layers)) {
    const index = geojsonvt({ type: 'FeatureCollection', features }, { maxZoom: z, indexMaxZoom: z, extent: 4096, buffer: 64 })
    pieces[name] = index.getTile(z, x, y) ?? { features: [] }
  }
  return vtpbf.fromGeojsonVt(pieces, { version: 2, extent: 4096 })
}

const tileOf = ([lng, lat]: [number, number], z: number): [number, number] => {
  const n = 2 ** z
  const s = Math.sin((lat * Math.PI) / 180)
  return [Math.floor(((lng + 180) / 360) * n), Math.floor((0.5 - Math.log((1 + s) / (1 - s)) / (4 * Math.PI)) * n)]
}

const rows_: Array<[string, number, number, number, Uint8Array]> = []
const range = (z: number) => {
  const [x0, y0] = tileOf(at(-420, 220), z)
  const [x1, y1] = tileOf(at(520, -640), z)
  const tiles: Array<[number, number]> = []
  for (let x = x0; x <= x1; x++) for (let y = y0; y <= y1; y++) tiles.push([x, y])
  return tiles
}
for (const [x, y] of range(16)) {
  const data = tile({ street_trees: trees, tree_rows: rows, sport_pitches: sports, golf_features: golf, road_glyphs: glyphs, ...ground,
    woods, object_areas: objectAreas, parking_areas: parking, object_lines: objectLines }, 16, x, y)
  fs.writeFileSync(path.join(out, `detail-16-${x}-${y}.mvt`), data)
  rows_.push(['http://tiles/parchment-objects/detail-{z}-{x}-{y}.mvt', 16, x, y, data])
}
for (const [x, y] of range(17)) {
  const data = tile({ street_furniture: furniture }, 17, x, y)
  fs.writeFileSync(path.join(out, `furniture-17-${x}-${y}.mvt`), data)
  rows_.push(['http://tiles/parchment-objects/furniture-{z}-{x}-{y}.mvt', 17, x, y, data])
}

for (const [x, y] of range(14)) {
  const data = tile(basemap, 14, x, y)
  fs.writeFileSync(path.join(out, `basemap-14-${x}-${y}.mvt`), data)
  rows_.push(['http://tiles/parchment-objects/basemap-{z}-{x}-{y}.mvt', 14, x, y, data])
}

// --- Terrain: 30 m up from the street to the park's north edge, a little across it too.
const metresPerUnit = (y: number) => 40075016.686 * Math.cos(Math.atan(Math.sinh(Math.PI * (1 - 2 * y))))
const streetY = (() => {
  const s = Math.sin((STREET[1] * Math.PI) / 180)
  return 0.5 - Math.log((1 + s) / (1 - s)) / (4 * Math.PI)
})()
const streetX = (STREET[0] + 180) / 360
const height = (x: number, y: number) => {
  const north = (streetY - y) * metresPerUnit(y)
  const east = (x - streetX) * metresPerUnit(y)
  return 10 + 30 / (1 + Math.exp(-(north - 60) / 40)) + 4 * Math.sin(east / 60)
}

function png(width: number, h: number, rgb: (px: number, py: number) => [number, number, number]): Buffer {
  const raw = Buffer.alloc((width * 3 + 1) * h)
  for (let py = 0; py < h; py++) for (let px = 0; px < width; px++) raw.set(rgb(px, py), py * (width * 3 + 1) + 1 + px * 3)
  const crcTable = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0 })
  const crc = (b: Buffer) => { let c = 0xffffffff; for (const v of b) c = crcTable[(c ^ v) & 0xff] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0 }
  const chunk = (type: string, data: Buffer) => { const t = Buffer.concat([Buffer.from(type), data]); const len = Buffer.alloc(4); len.writeUInt32BE(data.length); const c = Buffer.alloc(4); c.writeUInt32BE(crc(t)); return Buffer.concat([len, t, c]) }
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(width, 0); ihdr.writeUInt32BE(h, 4); ihdr.set([8, 2, 0, 0, 0], 8)
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))])
}
const [cx, cy] = tileOf(STREET, 14)
for (let z = 14; z >= 10; z--) {
  const shift = 14 - z
  const keys = new Set<string>()
  for (let dx = -2; dx <= 2; dx++) for (let dy = -2; dy <= 2; dy++) keys.add(`${(cx + dx) >> shift}/${(cy + dy) >> shift}`)
  for (const key of keys) {
    const [x, y] = key.split('/').map(Number)
    const n = 2 ** z
    const data = png(256, 256, (px, py) => {
      const v = Math.round((height((x + (px + 0.5) / 256) / n, (y + (py + 0.5) / 256) / n) + 32768) * 256)
      return [(v >> 16) & 255, (v >> 8) & 255, v & 255]
    })
    fs.writeFileSync(path.join(out, `${z}-${x}-${y}.terrarium.png`), data)
    rows_.push(['http://tiles/parchment-objects/{z}-{x}-{y}.terrarium.png', z, x, y, data])
  }
}

// --- The model pack.
const packName = JSON.parse(fs.readFileSync(path.join(web, 'src/lib/map-objects/model-pack.json'), 'utf8')).file
const pack = fs.readFileSync(path.join(web, 'public/models', packName))
fs.mkdirSync(path.join(root, 'metrics/integration/models'), { recursive: true })
fs.writeFileSync(path.join(root, 'metrics/integration/models/objects.pack'), pack)

const sql = [
  "delete from tiles where url_template like 'http://tiles/parchment-objects/%';",
  "delete from resources where url = 'http://models/objects.pack';",
  `insert into resources (url, kind, data, compressed, accessed) values ('http://models/objects.pack', 0, x'${pack.toString('hex')}', 0, 1578084741);`,
]
for (const [template, z, x, y, data] of rows_) sql.push(`insert into tiles (url_template, pixel_ratio, z, x, y, data, compressed, accessed) values ('${template}', 1, ${z}, ${x}, ${y}, x'${Buffer.from(data).toString('hex')}', 0, 1578084741);`)
execFileSync('sqlite3', [db], { input: sql.join('\n'), maxBuffer: 1 << 28 })
console.log(`wrote ${rows_.length} tiles to ${out}, the model pack, and ${db}`)
