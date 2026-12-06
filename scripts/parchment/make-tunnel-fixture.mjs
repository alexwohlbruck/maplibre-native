#!/usr/bin/env node
// Writes the tunnel render tests' synthetic fixtures into metrics/integration/tiles:
//
//   tunnels/14-x-y.mvt              a Barrelman-style `tunnel_cuts` tile with one road cut; the tiles round it are
//                                   missing, which both engines read as empty
//   tunnel-terrain/z-x-y.png        terrarium DEM tiles, 512 px, zooms 12-15: flat ground at 10 m rising to a ridge
//                                   at 16 m just west of the portal
//
// and puts them in metrics/cache-style.db too, where the render test runner reads `local://` tiles.
//
// The cut is the web's portal-mesh.test.ts fixture: a road running out 48 m east of a portal, 2.4 m below grade at
// the portal and climbing back to it at 6%, and its bore running 39 m west under the ridge.
//
//   node scripts/parchment/make-tunnel-fixture.mjs
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'
import { fileURLToPath } from 'node:url'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const tiles = path.join(root, 'metrics/integration/tiles')

const CUT_ZOOM = 14
// The middle of the z14 tile over San Francisco's Mission district
const tileOf = (lng, lat, z) => {
  const n = 2 ** z
  const s = Math.sin((lat * Math.PI) / 180)
  return [Math.floor(((lng + 180) / 360) * n), Math.floor((0.5 - Math.log((1 + s) / (1 - s)) / (4 * Math.PI)) * n)]
}
const [tx, ty] = tileOf(-122.4194, 37.7749, CUT_ZOOM)
const mercatorX = (tx + 0.5) / 2 ** CUT_ZOOM
const mercatorY = (ty + 0.5) / 2 ** CUT_ZOOM
const lng0 = mercatorX * 360 - 180
const lat0 = (Math.atan(Math.sinh(Math.PI * (1 - 2 * mercatorY))) * 180) / Math.PI
const metresPerDegreeLat = 111320
const metresPerDegreeLng = 111320 * Math.cos((lat0 * Math.PI) / 180)
const lngLat = (east, north = 0) => [lng0 + east / metresPerDegreeLng, lat0 + north / metresPerDegreeLat]

/** Ground height at a point `east` metres from the portal: 10 m, rising over 10 m to a ridge of 16 m west of it */
const ground = east => {
  const t = Math.min(1, Math.max(0, (4 - east) / 10))
  return 10 + 6 * t * t * (3 - 2 * t)
}

// The cut, every 3 m from 48 m out to 39 m in
const easts = []
for (let e = 48; e >= -39; e -= 3) easts.push(e)
const portal = easts.indexOf(0)
const open = easts.indexOf(42)
const floor = easts.map(e => (e < 0 ? 7.6 : Math.min(10, 7.6 + 0.06 * e)))
const walls = easts.map((e, i) => (e < 0 ? floor[i] + 5.4 : i <= open ? floor[i] : Math.max(ground(e), floor[i])))
const decimetres = values => values.map(v => Math.round(v * 10)).join(',')
let last = null
const line = easts
  .map(e => {
    const at = lngLat(e).map(v => Math.round(v * 1e7))
    const step = last ? [at[0] - last[0], at[1] - last[1]] : at
    last = at
    return step.join(',')
  })
  .join(';')
const cut = {
  id: 'road:1', kind: 'road', at: portal, open, left_edge: 3.5, right_edge: 3.5, line,
  floor: decimetres(floor), wall_left: decimetres(walls), wall_right: decimetres(walls),
  crown: 13, headroom: 4.6, base: 10,
}

// A vector tile, written as the web's cut-tile.test.ts writes one, with the extent Native's reader wants
const varint = n => {
  const out = []
  for (; n >= 0x80; n = Math.floor(n / 0x80)) out.push((n % 0x80) | 0x80)
  return [...out, n]
}
const field = (n, wire) => varint(n * 8 + wire)
const bytes = (n, b) => [...field(n, 2), ...varint(b.length), ...b]
const text = (n, s) => bytes(n, [...new TextEncoder().encode(s)])
const double = v => [...field(3, 1), ...new Uint8Array(Float64Array.of(v).buffer)]
const layer = (name, features) => {
  const keys = [...new Set(features.flatMap(Object.keys))]
  const values = []
  const index = v => (values.includes(v) ? values.indexOf(v) : values.push(v) - 1)
  const encoded = features.map(props => {
    const tags = Object.entries(props).flatMap(([k, v]) => [keys.indexOf(k), index(v)])
    return bytes(2, [...bytes(2, tags.flatMap(varint)), ...field(3, 0), 1, ...bytes(4, [9, 2, 2])])
  })
  return [
    ...text(1, name),
    ...encoded.flat(),
    ...keys.flatMap(k => text(3, k)),
    ...values.flatMap(v => bytes(4, typeof v === 'string' ? text(1, v) : Number.isInteger(v) ? [...field(4, 0), ...varint(v)] : double(v))),
    ...field(5, 0), ...varint(4096),
    ...field(15, 0), 2,
  ]
}

fs.mkdirSync(path.join(tiles, 'tunnels'), { recursive: true })
fs.writeFileSync(path.join(tiles, 'tunnels', `${CUT_ZOOM}-${tx}-${ty}.mvt`), new Uint8Array(bytes(3, layer('tunnel_cuts', [cut]))))

// Terrarium PNGs: height + 32768 as r * 256 + g + b / 256
const crcTable = Array.from({ length: 256 }, (_, n) => {
  let c = n
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1
  return c >>> 0
})
const crc = buf => {
  let c = 0xffffffff
  for (const b of buf) c = crcTable[(c ^ b) & 0xff] ^ (c >>> 8)
  return (c ^ 0xffffffff) >>> 0
}
const chunk = (type, data) => {
  const out = Buffer.alloc(12 + data.length)
  out.writeUInt32BE(data.length, 0)
  out.write(type, 4, 'ascii')
  data.copy(out, 8)
  out.writeUInt32BE(crc(Buffer.concat([Buffer.from(type, 'ascii'), data])), 8 + data.length)
  return out
}
const png = (size, pixel) => {
  const raw = Buffer.alloc(size * (size * 4 + 1))
  for (let y = 0; y < size; y++) {
    raw[y * (size * 4 + 1)] = 0
    for (let x = 0; x < size; x++) raw.set(pixel(x, y), y * (size * 4 + 1) + 1 + x * 4)
  }
  const header = Buffer.alloc(13)
  header.writeUInt32BE(size, 0)
  header.writeUInt32BE(size, 4)
  header.set([8, 6, 0, 0, 0], 8)
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', header), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))])
}
const SIZE = 512
const terrain = path.join(tiles, 'tunnel-terrain')
fs.mkdirSync(terrain, { recursive: true })
for (const [z, reach] of [[12, 1], [13, 1], [14, 2], [15, 3]]) {
  const [cx, cy] = tileOf(lng0, lat0, z)
  const n = 2 ** z
  for (let x = cx - reach; x <= cx + reach; x++) {
    for (let y = cy - reach; y <= cy + reach; y++) {
      // Each pixel at its top-left corner, as the engines sample it
      const image = png(SIZE, px => {
        const lng = ((x + px / SIZE) / n) * 360 - 180
        const v = ground((lng - lng0) * metresPerDegreeLng) + 32768
        const whole = Math.floor(v)
        return [whole >> 8, whole & 255, Math.floor((v - whole) * 256), 255]
      })
      fs.writeFileSync(path.join(terrain, `${z}-${x}-${y}.png`), image)
    }
  }
}

// The runner's cache, keyed as the runner asks: local:// read as http://
const cache = path.join(root, 'metrics/cache-style.db')
const rows = []
for (const dir of ['tunnels', 'tunnel-terrain']) {
  for (const file of fs.readdirSync(path.join(tiles, dir))) {
    const [z, x, y] = path.basename(file, path.extname(file)).split('-').map(Number)
    const template = `http://tiles/${dir}/{z}-{x}-{y}${path.extname(file)}`
    const data = fs.readFileSync(path.join(tiles, dir, file)).toString('hex')
    rows.push(`insert or replace into tiles (url_template, pixel_ratio, z, x, y, data, compressed, accessed) values ('${template}', 1, ${z}, ${x}, ${y}, x'${data}', 0, 1768091742);`)
  }
}
execFileSync('sqlite3', [cache], { input: `begin;\n${rows.join('\n')}\ncommit;\n` })

console.log(JSON.stringify({ portal: lngLat(0), tile: [CUT_ZOOM, tx, ty], at: portal, open }))
