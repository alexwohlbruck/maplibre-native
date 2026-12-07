// Writes the 3D landmark render-test fixtures and puts them in metrics/cache-style.db:
//   bun scripts/parchment/landmark-fixtures.ts
// - `landmarks` placement tiles, z12 to z16, encoded as Barrelman's `landmarkTile` encodes them: a point per landmark
//   with its feature id, `real` columns as MVT floats, nulls left out, sent to every tile its reach overlaps;
// - `buildings_3d` tiles, z14 to z16, holding synthetic footprints for some of the refs each landmark replaces, laid
//   over its model's plan extent, and neighbours around it that must stay;
// - basemap `building` tiles at z14 with two buildings by the Federal Reserve Bank: one wholly on what the model
//   covers in plan, which the footprint test hides, and one reaching past it, which stays;
// - the models, as Barrelman serves them (the placement baked into the GLB, bearing 0 and scale 1), under
//   metrics/integration/models/landmarks/ and as `http://models/landmarks/<file>`. The Eiffel Tower is left unbaked
//   and placed with its catalog bearing instead, so the placement's turn is exercised too.
// Needs Parchment's web app (`PARCHMENT_WEB`) for pbf, geojson-vt, vt-pbf and its GLB reader, and the landmarks
// repo (`LANDMARKS`, default ../landmarks) for the catalog, the models and the release's baking.
import { createHash } from 'node:crypto'
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'

const root = path.resolve(import.meta.dir, '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const repo = path.resolve(process.env.LANDMARKS ?? path.join(root, '../landmarks'))
const Pbf = (await import(path.join(web, 'node_modules/pbf/index.js'))).default
const geojsonvt = (await import(path.join(web, 'node_modules/geojson-vt/src/index.js'))).default
const vtpbf = (await import(path.join(web, 'node_modules/vt-pbf/index.js'))).default
const { parseGlb, poseGlb } = await import(path.join(web, 'src/lib/map-objects/glb.mjs'))
const { planCoverage, coveredNear } = await import(path.join(web, 'src/lib/map-objects/landmarks/landmark-coverage.ts'))
const { bakePlacement, glbBounds } = await import(path.join(repo, 'src/glb.ts'))
const out = path.join(root, 'metrics/integration/tiles/parchment-landmarks')
const models = path.join(root, 'metrics/integration/models/landmarks')
const db = path.join(root, 'metrics/cache-style.db')
fs.rmSync(out, { recursive: true, force: true })
fs.rmSync(models, { recursive: true, force: true })
fs.mkdirSync(out, { recursive: true })
fs.mkdirSync(models, { recursive: true })

/** Each landmark, by catalog id; `entrances` are added where its catalog sends none, to light doors in the night test. */
const CHOSEN: Array<{ id: string; bake?: boolean; entrances?: (box: Box) => number[][]; footprintTest?: boolean }> = [
  { id: 'bos-federal-reserve-bank', footprintTest: true },
  { id: 'eiffel-tower', bake: false },
  { id: 'cle-rock-and-roll-hall-of-fame' },
  { id: 'nyc-nathans-famous', entrances: b => [[(b.minX + b.maxX) / 2 - 4, 0, b.maxZ], [(b.minX + b.maxX) / 2 + 4, 0, b.maxZ]] },
  { id: 'agra-taj-mahal' },
  { id: 'kc-wheel' },
  { id: 'dubai-museum-of-the-future' },
  { id: 'empire-state-building' },
  { id: 'chrysler-building' },
  { id: 'statue-of-liberty' },
]
/** As many of a landmark's refs as are given footprints of their own. */
const REPLACED_FOOTPRINTS = 8
const MIN_ZOOM = 12
const MAX_ZOOM = 16

type Box = { minX: number; maxX: number; minZ: number; maxZ: number; height: number; coverage: any }
type Placement = {
  fid: number; id: string; name: string; model: string; detail: string | null; detailzoom: number | null
  lng: number; lat: number; bearing: number; scale: number; elevation: number; minzoom: number; height: number
  replaces: string[]; wikidata: string | null; attribution: string | null; entrances: number[][] | null
  radius: number; box: Box; footprintTest: boolean
}

const read = (file: string) => JSON.parse(fs.readFileSync(path.join(repo, file), 'utf8'))
const sha256 = (bytes: Uint8Array) => createHash('sha256').update(bytes).digest('hex')
const modelRows: Array<[string, Uint8Array]> = []
function serve(id: string, bytes: Uint8Array): string {
  const file = `${id}.${sha256(bytes).slice(0, 12)}.glb`
  fs.writeFileSync(path.join(models, file), bytes)
  modelRows.push([file, bytes])
  return file
}
const plan = (bytes: Uint8Array): Box => {
  const glb = parseGlb(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength))
  // The web layer's own plan coverage, at rest, which its footprint test reads.
  return { minX: glb.min[0], maxX: glb.max[0], minZ: glb.min[2], maxZ: glb.max[2], height: glb.max[1], coverage: planCoverage(glb, poseGlb(glb, 0)) }
}

const placements: Placement[] = CHOSEN.map((chosen, i) => {
  const l = read(`catalog/landmarks/${chosen.id}.json`)
  const m = read(`catalog/models/${l.model}.json`)
  const bake = chosen.bake !== false
  const placement = { bearing: l.bearing ?? 0, scale: l.scale ?? 1 }
  const at = (file: string) => {
    const raw = new Uint8Array(fs.readFileSync(path.join(repo, file)))
    return bake ? bakePlacement(raw, placement) : raw
  }
  const low = at(m.file)
  const detail = m.detail ? at(m.detail) : null
  const bounds = glbBounds(low)
  const outer = detail ? glbBounds(detail) : bounds
  const box = plan(low)
  const elevation = l.elevation ?? 0
  return {
    fid: i + 1,
    id: l.id,
    name: l.name,
    // Barrelman names the low model `<id>-low` and the detail `<id>-detail` (landmark-import.service.ts).
    model: serve(`${l.id}-low`, low),
    detail: detail ? serve(`${l.id}-detail`, detail) : null,
    detailzoom: detail ? (m.detailZoom ?? 17) : null,
    lng: l.lng,
    lat: l.lat,
    bearing: bake ? 0 : placement.bearing,
    scale: bake ? 1 : placement.scale,
    elevation,
    minzoom: l.minzoom ?? 14,
    height: Math.round((Math.max(bounds.height, outer.height) * (bake ? 1 : placement.scale) + elevation) * 10) / 10,
    replaces: l.replaces ?? [],
    wikidata: l.wikidata ?? null,
    attribution: m.attribution ?? null,
    entrances: chosen.entrances?.(box) ?? null,
    radius: Math.max(bounds.radius, outer.radius) * (bake ? 1 : placement.scale),
    box,
    footprintTest: !!chosen.footprintTest,
  }
})

// --- Web mercator, as PostGIS's ST_TileEnvelope and ST_Transform(…, 3857) have it.
const R = 6378137
const HALF = Math.PI * R
const mercator = (lng: number, lat: number): [number, number] =>
  [(lng * Math.PI * R) / 180, R * Math.log(Math.tan(Math.PI / 4 + (lat * Math.PI) / 360))]
const envelope = (z: number, x: number, y: number) => {
  const size = (2 * HALF) / 2 ** z
  return { minX: -HALF + x * size, maxX: -HALF + (x + 1) * size, minY: HALF - (y + 1) * size, maxY: HALF - y * size, size }
}
const tileOf = (lng: number, lat: number, z: number): [number, number] => {
  const [mx, my] = mercator(lng, lat)
  const size = (2 * HALF) / 2 ** z
  return [Math.floor((mx + HALF) / size), Math.floor((HALF - my) / size)]
}
/** The plan-view square a model can cover: ST_Expand(point, radius / cos(lat)) in 3857. */
const reach = (p: Placement) => {
  const [mx, my] = mercator(p.lng, p.lat)
  const r = p.radius / Math.cos((p.lat * Math.PI) / 180)
  return { minX: mx - r, maxX: mx + r, minY: my - r, maxY: my + r }
}

// --- The placement tile, written field by field as ST_AsMVT writes it.
type Value = { string: string } | { float: number }
function landmarkTile(z: number, x: number, y: number): Uint8Array | null {
  const env = envelope(z, x, y)
  const features: Array<{ id: number; props: Array<[string, Value]>; at: [number, number] }> = []
  for (const p of placements) {
    const r = reach(p)
    if (r.maxX < env.minX || r.minX > env.maxX || r.maxY < env.minY || r.minY > env.maxY) continue
    const [mx, my] = mercator(p.lng, p.lat)
    // ST_AsMVTGeom(geom, env, 4096, 4096, true): snapped to the grid, kept within a full tile's buffer.
    const at: [number, number] = [Math.round(((mx - env.minX) / env.size) * 4096), Math.round(((env.maxY - my) / env.size) * 4096)]
    if (at.some(c => c < -4096 || c > 8192)) continue
    const props: Array<[string, Value | null]> = [
      ['id', { string: p.id }],
      ['name', { string: p.name }],
      ['model', { string: p.model }],
      ['detail', p.detail ? { string: p.detail } : null],
      ['detailzoom', p.detailzoom !== null ? { float: p.detailzoom } : null],
      ['bearing', { float: p.bearing }],
      ['scale', { float: p.scale }],
      ['elevation', { float: p.elevation }],
      ['minzoom', { float: p.minzoom }],
      ['height', { float: p.height }],
      ['replaces', { string: p.replaces.join(' ') }],
      ['wikidata', p.wikidata ? { string: p.wikidata } : null],
      ['attribution', p.attribution ? { string: p.attribution } : null],
      ['entrances', p.entrances ? { string: JSON.stringify(p.entrances) } : null],
      ['source', { string: 'barrelman' }],
    ]
    features.push({ id: p.fid, props: props.filter((e): e is [string, Value] => !!e[1]), at })
  }
  if (!features.length) return null
  const keys: string[] = []
  const values: Value[] = []
  const valueIndex = new Map<string, number>()
  const tagged = features.map(f => ({
    ...f,
    tags: f.props.flatMap(([key, value]) => {
      if (!keys.includes(key)) keys.push(key)
      const k = JSON.stringify(value)
      if (!valueIndex.has(k)) {
        valueIndex.set(k, values.length)
        values.push(value)
      }
      return [keys.indexOf(key), valueIndex.get(k)!]
    }),
  }))
  const zigzag = (n: number) => (n << 1) ^ (n >> 31)
  const pbf = new Pbf()
  pbf.writeMessage(3, (_: unknown, layer: any) => {
    layer.writeVarintField(15, 2)
    layer.writeStringField(1, 'landmarks')
    for (const f of tagged) {
      layer.writeMessage(2, (_: unknown, feature: any) => {
        feature.writeVarintField(1, f.id)
        feature.writePackedVarint(2, f.tags)
        feature.writeVarintField(3, 1)
        feature.writePackedVarint(4, [9, zigzag(f.at[0]), zigzag(f.at[1])])
      }, null)
    }
    for (const key of keys) layer.writeStringField(3, key)
    for (const value of values) {
      layer.writeMessage(4, (_: unknown, v: any) => {
        if ('string' in value) v.writeStringField(1, value.string)
        else v.writeFloatField(2, value.float)
      }, null)
    }
    layer.writeVarintField(5, 4096)
  }, null)
  return pbf.finish()
}

// --- Buildings: synthetic footprints in each model's plan, turned and scaled as the layer places the model.
type Feature = { type: 'Feature'; id?: number; properties: Record<string, any>; geometry: any }
const METERS_PER_DEGREE = 111319.49079327357
const modelToLngLat = (p: Placement, x: number, z: number): [number, number] => {
  const k = Math.cos((p.lat * Math.PI) / 180) * METERS_PER_DEGREE
  const b = (p.bearing * Math.PI) / 180
  const east = p.scale * (Math.cos(b) * x - Math.sin(b) * z)
  const south = p.scale * (Math.sin(b) * x + Math.cos(b) * z)
  return [p.lng + east / k, p.lat - south / 110574]
}
const rect = (p: Placement, x0: number, z0: number, x1: number, z1: number) => {
  const ring = [modelToLngLat(p, x0, z0), modelToLngLat(p, x1, z0), modelToLngLat(p, x1, z1), modelToLngLat(p, x0, z1)]
  return { type: 'Polygon', coordinates: [[...ring, ring[0]]] }
}

const buildings3d: Feature[] = []
const basemapBuildings: Feature[] = []
let neighbour = 900000001
for (const p of placements) {
  const { minX, maxX, minZ, maxZ, height } = p.box
  const [w, d] = [maxX - minX, maxZ - minZ]
  // Strips across the middle 80% of the plan, one per replaced ref; each as tall as most of the model.
  const refs = p.replaces.slice(0, REPLACED_FOOTPRINTS)
  refs.forEach((ref, i) => {
    const x0 = minX + w * (0.1 + (0.8 * i) / refs.length)
    const x1 = minX + w * (0.1 + (0.8 * (i + 1)) / refs.length)
    buildings3d.push({ type: 'Feature', properties: { id: ref, render_height: Math.min(height * 0.6, 120), render_min_height: 0 },
      geometry: rect(p, x0, minZ + d * 0.1, x1, maxZ - d * 0.1) })
  })
  // A neighbour off each side, clear of the model's plan by 8 m.
  const gap = 8
  const sides: Array<[number, number, number, number]> = [
    [minX - gap - 18, minZ, minX - gap, minZ + Math.min(d, 30)],
    [maxX + gap, maxZ - Math.min(d, 30), maxX + gap + 18, maxZ],
    [minX, minZ - gap - 16, minX + Math.min(w, 34), minZ - gap],
    [maxX - Math.min(w, 34), maxZ + gap, maxX, maxZ + gap + 16],
  ]
  sides.forEach(([x0, z0, x1, z1], i) => {
    buildings3d.push({ type: 'Feature', properties: { id: `way/${neighbour++}`, render_height: 8 + 4 * i, render_min_height: 0 },
      geometry: rect(p, x0, z0, x1, z1) })
  })
  if (p.footprintTest) {
    const [x, z] = coveredSquare(p.box, 16)
    // Wholly on what the model covers, hidden by the footprint test; and one reaching 15 m past its plan, which stays.
    basemapBuildings.push({ type: 'Feature', id: 7001, properties: { render_height: 24, render_min_height: 0 },
      geometry: rect(p, x - 8, z - 8, x + 8, z + 8) })
    basemapBuildings.push({ type: 'Feature', id: 7002, properties: { render_height: 30, render_min_height: 0 },
      geometry: rect(p, maxX - 20, z - 8, maxX + 15, z + 12) })
  }
}

/** The centre of the `side`-metre square nearest the plan's middle that lies wholly on what the model covers. */
function coveredSquare(box: Box, side: number): [number, number] {
  const [cx, cz] = [(box.minX + box.maxX) / 2, (box.minZ + box.maxZ) / 2]
  const covered = (x: number, z: number) => {
    for (let u = -side / 2; u <= side / 2; u += 1) for (let v = -side / 2; v <= side / 2; v += 1) if (!coveredNear(box.coverage, x + u, z + v, 0)) return false
    return true
  }
  let best: [number, number] | null = null
  for (let x = box.minX + side / 2; x <= box.maxX - side / 2; x += 2)
    for (let z = box.minZ + side / 2; z <= box.maxZ - side / 2; z += 2)
      if (covered(x, z) && (!best || Math.hypot(x - cx, z - cz) < Math.hypot(best[0] - cx, best[1] - cz))) best = [x, z]
  if (!best) throw new Error(`no ${side} m square of the model is covered`)
  return best
}

function vectorTile(layers: Record<string, Feature[]>, z: number, x: number, y: number): Uint8Array | null {
  const pieces: Record<string, any> = {}
  for (const [name, features] of Object.entries(layers)) {
    const index = geojsonvt({ type: 'FeatureCollection', features }, { maxZoom: z, indexMaxZoom: z, extent: 4096, buffer: 64 })
    const tile = index.getTile(z, x, y)
    if (tile?.features.length) pieces[name] = tile
  }
  return Object.keys(pieces).length ? vtpbf.fromGeojsonVt(pieces, { version: 2, extent: 4096 }) : null
}

/** The tiles around every landmark, out to twice its reach: what the tests can see. */
function tilesAt(z: number): Array<[number, number]> {
  const keys = new Set<string>()
  for (const p of placements) {
    const r = Math.max(p.radius * 2, 400)
    const k = Math.cos((p.lat * Math.PI) / 180) * METERS_PER_DEGREE
    const [x0, y0] = tileOf(p.lng - r / k, p.lat + r / 110574, z)
    const [x1, y1] = tileOf(p.lng + r / k, p.lat - r / 110574, z)
    for (let x = x0; x <= x1; x++) for (let y = y0; y <= y1; y++) keys.add(`${x}/${y}`)
  }
  return [...keys].map(k => k.split('/').map(Number) as [number, number])
}

const rows: Array<[string, number, number, number, Uint8Array]> = []
const write = (group: string, z: number, x: number, y: number, data: Uint8Array | null) => {
  if (!data) return
  fs.writeFileSync(path.join(out, `${group}-${z}-${x}-${y}.mvt`), data)
  rows.push([`http://tiles/parchment-landmarks/${group}-{z}-{x}-{y}.mvt`, z, x, y, data])
}
for (let z = MIN_ZOOM; z <= MAX_ZOOM; z++) for (const [x, y] of tilesAt(z)) write('landmarks', z, x, y, landmarkTile(z, x, y))
for (let z = 14; z <= 16; z++) for (const [x, y] of tilesAt(z)) write('buildings', z, x, y, vectorTile({ buildings_3d: buildings3d }, z, x, y))
for (const [x, y] of tilesAt(14)) write('basemap', 14, x, y, vectorTile({ building: basemapBuildings }, 14, x, y))

const sql = [
  "delete from tiles where url_template like 'http://tiles/parchment-landmarks/%';",
  "delete from resources where url like 'http://models/landmarks/%';",
]
for (const [file, bytes] of modelRows) sql.push(`insert into resources (url, kind, data, compressed, accessed) values ('http://models/landmarks/${file}', 0, x'${Buffer.from(bytes).toString('hex')}', 0, 1578084741);`)
for (const [template, z, x, y, data] of rows) sql.push(`insert into tiles (url_template, pixel_ratio, z, x, y, data, compressed, accessed) values ('${template}', 1, ${z}, ${x}, ${y}, x'${Buffer.from(data).toString('hex')}', 0, 1578084741);`)
execFileSync('sqlite3', [db], { input: sql.join('\n'), maxBuffer: 1 << 28 })
for (const p of placements) console.log(`${p.id}: ${p.model}${p.detail ? ` + ${p.detail} from z${p.detailzoom}` : ''}, [${p.lng}, ${p.lat}], bearing ${p.bearing}, reach ${p.radius.toFixed(0)} m, height ${p.height} m, plan x ${p.box.minX.toFixed(0)}..${p.box.maxX.toFixed(0)} z ${p.box.minZ.toFixed(0)}..${p.box.maxZ.toFixed(0)}`)
console.log(`wrote ${rows.length} tiles to ${out}, ${modelRows.length} models to ${models}, and ${db}`)
