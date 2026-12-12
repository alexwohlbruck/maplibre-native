// Spike S1 benchmark: renders 256-point raster tiles at ratio 2 (512 px) from Parchment's style.
//   node bench.mjs --style style.json --variant flat|full|terrain --zooms 10,14,16,18 --out /out [--grid 4] [--warm 1]
//   --offset N shifts the grid diagonally (parallel workers take disjoint tiles).
//   --passes N repeats the whole tile set in the same process; each pass reports wall time and tiles/s.
//   --stride N spaces the grid's tiles N apart so no two share source tiles.
//   --encode webp skips PNG; --warm 0 skips re-renders (throughput runs).
// Env: TILES_ORIGIN (default https://api.parchment.app/proxy/barrelman), ASSETS_DIR (web/public), CACHE_DIR.
import { createHash } from 'node:crypto'
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { createRequire } from 'node:module'
import { parseArgs } from 'node:util'

const require = createRequire(import.meta.url)
const mbgl = require('@maplibre/maplibre-gl-native')
const sharp = require('sharp')

const { values: args } = parseArgs({
  options: {
    style: { type: 'string' },
    variant: { type: 'string', default: 'flat' },
    zooms: { type: 'string', default: '10,14,16,18' },
    places: { type: 'string', default: 'nyc,charlotte,rural' },
    grid: { type: 'string', default: '4' },
    out: { type: 'string', default: '/out' },
    samples: { type: 'string', default: '' },
    warm: { type: 'string', default: '1' },
    label: { type: 'string', default: '' },
    encode: { type: 'string', default: 'both' },
    stride: { type: 'string', default: '1' },
    offset: { type: 'string', default: '0' },
    passes: { type: 'string', default: '1' },
  },
})

const TILES_ORIGIN = process.env.TILES_ORIGIN ?? 'https://api.parchment.app/proxy/barrelman'
const ASSETS_DIR = process.env.ASSETS_DIR ?? '/assets'
const CACHE_DIR = process.env.CACHE_DIR ?? '/cache'
const ASSETS = 'http://assets.local'
const PLACES = {
  nyc: [-73.9855, 40.758],
  charlotte: [-80.8431, 35.2271],
  rural: [-80.35, 35.75],
}

const net = { hits: 0, misses: 0, bytes: 0 }

function styleFor(path, variant) {
  const text = readFileSync(path, 'utf8').replaceAll('{{tiles}}', TILES_ORIGIN).replaceAll('{{assets}}', ASSETS)
  const style = JSON.parse(text)
  const dropSources = new Set(['globe', 'globe-relief'])
  if (variant === 'flat') {
    delete style.sky
    for (const s of ['landmarks', 'furniture', 'indoor']) dropSources.add(s)
  }
  for (const s of dropSources) delete style.sources[s]
  style.layers = style.layers.filter(
    (l) => !dropSources.has(l.source) && !(variant === 'flat' && l.type === 'fill-extrusion'),
  )
  delete style.projection
  if (variant === 'terrain') {
    style.sources['terrain-dem'] = {
      type: 'raster-dem', encoding: 'terrarium', tileSize: 512, maxzoom: 14,
      tiles: ['https://tiles.mapterhorn.com/{z}/{x}/{y}.webp'],
    }
    style.terrain = { source: 'terrain-dem', exaggeration: 1 }
    const at = style.layers.findIndex((l) => l.type === 'line')
    style.layers.splice(at, 0, {
      id: 'Hillshade', type: 'hillshade', source: 'terrain-dem',
      paint: { 'hillshade-exaggeration': 0.4 },
    })
  }
  return style
}

function cached(url, fetcher) {
  const key = join(CACHE_DIR, createHash('sha1').update(url).digest('hex'))
  if (existsSync(key)) {
    net.hits++
    return Promise.resolve(readFileSync(key))
  }
  net.misses++
  return fetcher().then((buf) => {
    if (buf) writeFileSync(key, buf)
    return buf
  })
}

// callback() with no arguments means no content; callback(null, {}) hands the engine a null body and crashes glyph parsing.
function request(req, callback) {
  const url = req.url
  if (url.startsWith(ASSETS)) {
    const file = join(ASSETS_DIR, decodeURIComponent(url.slice(ASSETS.length).split('?')[0]))
    if (!existsSync(file)) return callback()
    return callback(null, { data: readFileSync(file) })
  }
  cached(url, async () => {
    const res = await fetch(url, { headers: { 'User-Agent': 'parchment-render-spike' } })
    if (res.status === 204 || res.status === 404) return Buffer.alloc(0)
    if (!res.ok) throw new Error(`${res.status} ${url}`)
    const buf = Buffer.from(await res.arrayBuffer())
    net.bytes += buf.length
    return buf
  }).then(
    (data) => (data?.length ? callback(null, { data }) : callback()),
    (err) => callback(err),
  )
}

const lon2x = (lon, z) => Math.floor(((lon + 180) / 360) * 2 ** z)
const lat2y = (lat, z) => {
  const r = (lat * Math.PI) / 180
  return Math.floor(((1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2) * 2 ** z)
}
const x2lon = (x, z) => (x / 2 ** z) * 360 - 180
const y2lat = (y, z) => {
  const n = Math.PI - (2 * Math.PI * y) / 2 ** z
  return (180 / Math.PI) * Math.atan(0.5 * (Math.exp(n) - Math.exp(-n)))
}

const map = new mbgl.Map({ request, ratio: 2, mode: 'tile' })
const render = (opts) =>
  new Promise((resolve, reject) => map.render(opts, (err, px) => (err ? reject(err) : resolve(px))))

function renderTile(z, x, y) {
  return render({
    zoom: z - 1,
    center: [x2lon(x + 0.5, z), y2lat(y + 0.5, z)],
    width: 256,
    height: 256,
  })
}

const pct = (arr, p) => {
  const s = [...arr].sort((a, b) => a - b)
  return s[Math.min(s.length - 1, Math.floor((p / 100) * s.length))]
}
const ms = (t) => (t === undefined || Number.isNaN(t) ? null : Number(t.toFixed(1)))

const t0 = performance.now()
map.load(styleFor(args.style, args.variant))
const loadMs = performance.now() - t0
const cpu0 = process.cpuUsage()
const wall0 = performance.now()

const samples = new Set(args.samples.split(',').filter(Boolean))
mkdirSync(args.out, { recursive: true })
const grid = Number(args.grid)
const stride = Number(args.stride)
const offset = Number(args.offset)
const results = []
const passes = []
let first = null

for (let pass = 0; pass < Number(args.passes); pass++) {
const passStart = performance.now()
const total = []
let passTiles = 0
for (const z of args.zooms.split(',').map(Number)) {
  const row = { z, cold: [], warm: [], png: [], webp: [], pngMs: [], webpMs: [] }
  for (const place of args.places.split(',')) {
    const [lon, lat] = PLACES[place]
    const cx = lon2x(lon, z), cy = lat2y(lat, z)
    for (let dy = 0; dy < grid; dy++) {
      for (let dx = 0; dx < grid; dx++) {
        const x = cx + offset + (dx - (grid >> 1)) * stride, y = cy + offset + (dy - (grid >> 1)) * stride
        const tileStart = performance.now()
        let t = tileStart
        const px = await renderTile(z, x, y)
        const cold = performance.now() - t
        if (first === null) first = cold
        else row.cold.push(cold)
        for (let i = 0; i < Number(args.warm); i++) {
          t = performance.now()
          await renderTile(z, x, y)
          row.warm.push(performance.now() - t)
        }
        const raw = { raw: { width: 512, height: 512, channels: 4 } }
        t = performance.now()
        const webp = await sharp(px, raw).webp({ quality: 90, smartSubsample: true }).toBuffer()
        row.webpMs.push(performance.now() - t)
        row.webp.push(webp.length)
        passTiles++
        total.push(performance.now() - tileStart)
        if (args.encode === 'webp') continue
        t = performance.now()
        const png = await sharp(px, raw).png({ compressionLevel: 6 }).toBuffer()
        row.pngMs.push(performance.now() - t)
        row.png.push(png.length)
        if (dx === grid >> 1 && dy === grid >> 1 && samples.has(place)) {
          writeFileSync(join(args.out, `${args.label || args.variant}-${place}-z${z}.webp`), webp)
          writeFileSync(join(args.out, `${args.label || args.variant}-${place}-z${z}.png`), png)
        }
      }
    }
  }
  const summary = {
    z,
    tiles: row.cold.length + (results.length === 0 ? 1 : 0),
    coldP50: ms(pct(row.cold, 50)), coldP95: ms(pct(row.cold, 95)),
    warmP50: ms(pct(row.warm, 50)), warmP95: ms(pct(row.warm, 95)),
    webpEncP50: ms(pct(row.webpMs, 50)), pngEncP50: ms(pct(row.pngMs, 50)),
    webpKbP50: ms(pct(row.webp, 50) / 1024), webpKbP95: ms(pct(row.webp, 95) / 1024),
    pngKbP50: ms(pct(row.png, 50) / 1024), pngKbP95: ms(pct(row.png, 95) / 1024),
  }
  if (pass === 0) results.push(summary)
  console.error(JSON.stringify({ pass, ...summary }))
}
const passMs = performance.now() - passStart
passes.push({
  pass, tiles: passTiles, wallMs: ms(passMs), tilesPerSec: Number(((passTiles * 1000) / passMs).toFixed(1)),
  tileP50: ms(pct(total, 50)), tileP95: ms(pct(total, 95)),
})
}

const wall = performance.now() - wall0
const cpu = process.cpuUsage(cpu0)
const report = {
  label: args.label || args.variant,
  variant: args.variant,
  styleLoadMs: ms(loadMs),
  firstTileMs: ms(first),
  renderWallMs: ms(wall),
  tiles: results.reduce((n, r) => n + r.tiles, 0),
  cores: Number(((cpu.user + cpu.system) / 1000 / wall).toFixed(2)),
  maxRssMb: Math.round(process.resourceUsage().maxRSS / 1024),
  net,
  passes,
  results,
}
console.log(JSON.stringify(report))
map.release()
