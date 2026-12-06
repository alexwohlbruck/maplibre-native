// Writes the synthetic deck render-test fixtures and puts them in metrics/cache-style.db:
//   bun scripts/parchment/deck-fixtures.ts
// - a z16 detail tile at the web's arched-bridge.brm fixture, with a `bridge_decks` feature, a flat bridge line in
//   `transportation`, and the mesh in field 20 (the web's own deck-tiles.ts helpers), and its empty neighbours;
// - terrarium DEM tiles, z10 to z14, of a valley 15 m deep under the bridge.
// Needs Parchment's web app (`PARCHMENT_WEB`, default ../parchment/web) for its helpers, geojson-vt and vt-pbf.
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'

const root = path.resolve(import.meta.dir, '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const { deckTile, vectorTile } = await import(path.join(web, 'src/lib/map-decks/baked/fixtures/deck-tiles.ts'))
const geojsonvt = (await import(path.join(web, 'node_modules/geojson-vt/src/index.js'))).default
const vtpbf = (await import(path.join(web, 'node_modules/vt-pbf/index.js'))).default
const out = path.join(root, 'metrics/integration/tiles/parchment-decks')
const db = path.join(root, 'metrics/cache-style.db')

const mesh = new Uint8Array(fs.readFileSync(path.join(web, 'src/lib/map-decks/baked/fixtures/arched-bridge.brm')))
const file = `${'a'.repeat(64)}.brm`
const ends: Array<[number, number]> = [[-74, 40.7], [-73.998, 40.7]]
const [x0, y0] = [19296, 24643]
const line = (points: Array<[number, number]>) => points.map(([lng, lat], i) => i ? [Math.round((lng - points[i - 1][0]) * 1e7), Math.round((lat - points[i - 1][1]) * 1e7)] : [Math.round(lng * 1e7), Math.round(lat * 1e7)]).map(p => p.join(',')).join(';')

function detailTile(x: number, y: number): Uint8Array {
  const layer = (features: Array<[object, Array<[number, number]>]>) => geojsonvt({ type: 'FeatureCollection', features: features.map(([properties, coordinates]) => ({ type: 'Feature', properties, geometry: { type: 'LineString', coordinates } })) }, { maxZoom: 16, extent: 4096, buffer: 64 }).getTile(16, x, y) ?? { features: [] }
  const mvt = vtpbf.fromGeojsonVt({
    bridge_decks: layer([[{ id: '1', mesh: file, line: line(ends) }, ends]]),
    // The bridge, and a road along the valley under it.
    transportation: layer([[{ class: 'primary', brunnel: 'bridge' }, ends], [{ class: 'minor' }, [[-73.999, 40.698], [-73.999, 40.702]]]]),
  }, { version: 2, extent: 4096 })
  // The deck field after the tile's layers, as Barrelman writes it: the web helper's tile with no layer, minus its stub.
  const field = new Uint8Array(vectorTile(x === x0 && y === y0 ? deckTile([mesh]) : deckTile([]))).slice(5)
  return new Uint8Array([...mvt, ...field])
}

const metresPerUnit = (y: number) => 40075016.686 * Math.cos(Math.atan(Math.sinh(Math.PI * (1 - 2 * y))))
const bridgeX = (-73.999 + 180) / 360
/** Metres: 15 m down under the middle of the bridge, the ground at 0 around its ends. */
const height = (x: number, y: number) => -15 * Math.exp(-((((x - bridgeX) * metresPerUnit(y)) / 40) ** 2))

function png(width: number, height: number, rgb: (px: number, py: number) => [number, number, number]): Buffer {
  const raw = Buffer.alloc((width * 3 + 1) * height)
  for (let py = 0; py < height; py++) for (let px = 0; px < width; px++) raw.set(rgb(px, py), py * (width * 3 + 1) + 1 + px * 3)
  const crcTable = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0 })
  const crc = (b: Buffer) => { let c = 0xffffffff; for (const v of b) c = crcTable[(c ^ v) & 0xff] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0 }
  const chunk = (type: string, data: Buffer) => { const t = Buffer.concat([Buffer.from(type), data]); const len = Buffer.alloc(4); len.writeUInt32BE(data.length); const c = Buffer.alloc(4); c.writeUInt32BE(crc(t)); return Buffer.concat([len, t, c]) }
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(width, 0); ihdr.writeUInt32BE(height, 4); ihdr.set([8, 2, 0, 0, 0], 8)
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))])
}

function demTile(z: number, x: number, y: number): Buffer {
  const n = 2 ** z
  return png(256, 256, (px, py) => {
    const [mx, my] = [(x + (px + 0.5) / 256) / n, (y + (py + 0.5) / 256) / n]
    const v = Math.round((height(mx, my) + 32768) * 256)
    return [(v >> 16) & 255, (v >> 8) & 255, v & 255]
  })
}

const rows: Array<[string, number, number, number, Uint8Array]> = []
for (let dx = -1; dx <= 1; dx++) for (let dy = -1; dy <= 1; dy++) {
  const data = detailTile(x0 + dx, y0 + dy)
  fs.writeFileSync(path.join(out, `16-${x0 + dx}-${y0 + dy}.mvt`), data)
  rows.push(['http://tiles/parchment-decks/{z}-{x}-{y}.mvt?decks=1', 16, x0 + dx, y0 + dy, data])
}
const tiles14 = new Set<string>()
for (let dx = -3; dx <= 3; dx++) for (let dy = -3; dy <= 3; dy++) tiles14.add(`${(x0 >> 2) + dx}/${(y0 >> 2) + dy}`)
for (let z = 14; z >= 10; z--) {
  const shift = 14 - z
  const keys = new Set([...tiles14].map(k => k.split('/').map(Number).map(v => v >> shift).join('/')))
  for (const key of keys) {
    const [x, y] = key.split('/').map(Number)
    const data = demTile(z, x, y)
    fs.writeFileSync(path.join(out, `${z}-${x}-${y}.terrarium.png`), data)
    rows.push(['http://tiles/parchment-decks/{z}-{x}-{y}.terrarium.png', z, x, y, data])
  }
}
const sql = ["delete from tiles where url_template like 'http://tiles/parchment-decks/%';"]
for (const [template, z, x, y, data] of rows) sql.push(`insert into tiles (url_template, pixel_ratio, z, x, y, data, compressed, accessed) values ('${template}', 1, ${z}, ${x}, ${y}, x'${Buffer.from(data).toString('hex')}', 0, 1578084741);`)
execFileSync('sqlite3', [db], { input: sql.join('\n') })
console.log(`wrote ${rows.length} tiles to ${out} and ${db}`)
