// Writes the street trees the `landmarks/lawn-objects` render test plants on the Museum of the Future's grass podium,
// and puts them in metrics/cache-style.db:
//   bun scripts/parchment/landmark-lawn-fixtures.ts
// A tree every few metres across the podium, in a `street_trees` layer at z16, as Barrelman's detail bundle carries
// them. Needs Parchment's web app (`PARCHMENT_WEB`) for geojson-vt and vt-pbf.
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'

const root = path.resolve(import.meta.dir, '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const geojsonvt = (await import(path.join(web, 'node_modules/geojson-vt/src/index.js'))).default
const vtpbf = (await import(path.join(web, 'node_modules/vt-pbf/index.js'))).default
const out = path.join(root, 'metrics/integration/tiles/parchment-landmarks')
const db = path.join(root, 'metrics/cache-style.db')
const TEMPLATE = 'http://tiles/parchment-landmarks/lawn-trees-{z}-{x}-{y}.mvt'

/** The placement as the landmark tiles carry it: bearing 0, scale 1, so model x is east and z south. */
const [LNG, LAT] = [55.281829833984375, 25.219113055221342]
const at = (east: number, south: number): [number, number] =>
  [LNG + east / (111320 * Math.cos((LAT * Math.PI) / 180)), LAT - south / 110574]

/** Points of the podium's lawn, in model metres. */
const lawn: Array<[number, number]> = [[-52, 22], [-36, 4], [-36, 40], [-36, 59], [-19, -15], [-19, 22], [-19, 59], [-3, -33], [-3, 59]]
let next = 1
const trees = lawn.map(([east, south], i) => ({
  type: 'Feature', id: next, properties: { id: `node/${next++}`, denotation: 'park', genus: i % 2 ? 'Phoenix' : 'Quercus' },
  geometry: { type: 'Point', coordinates: at(east, south) },
}))

const z = 16
const index = geojsonvt({ type: 'FeatureCollection', features: trees }, { maxZoom: z, indexMaxZoom: z, extent: 4096, buffer: 64 })
const tileOf = ([lng, lat]: [number, number]) => {
  const n = 2 ** z
  const y = Math.log(Math.tan(Math.PI / 4 + (lat * Math.PI) / 360))
  return [Math.floor(((lng + 180) / 360) * n), Math.floor(((1 - y / Math.PI) / 2) * n)]
}
const keys = new Set(trees.map(t => tileOf(t.geometry.coordinates as [number, number]).join('/')))
const sql = [`delete from tiles where url_template = '${TEMPLATE}';`]
for (const key of keys) {
  const [x, y] = key.split('/').map(Number)
  const tile = index.getTile(z, x, y)
  if (!tile?.features.length) continue
  const data = vtpbf.fromGeojsonVt({ street_trees: tile }, { version: 2, extent: 4096 })
  fs.writeFileSync(path.join(out, `lawn-trees-${z}-${x}-${y}.mvt`), data)
  sql.push(`insert into tiles (url_template, pixel_ratio, z, x, y, data, compressed, accessed) values ('${TEMPLATE}', 1, ${z}, ${x}, ${y}, x'${Buffer.from(data).toString('hex')}', 0, 1578084741);`)
}
execFileSync('sqlite3', [db], { input: sql.join('\n') })
console.log(`wrote ${trees.length} trees in ${keys.size} tiles`)
