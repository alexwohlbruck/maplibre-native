// Writes the web's road beds and raised bridge labels on synthetic decks to test/fixtures/parchment/decks: run from Parchment's web directory, `bun <engine>/scripts/parchment/deck-ground-goldens.ts`.
import fs from 'node:fs'
import path from 'node:path'

const root = path.resolve(import.meta.dir, '../..')
const web = process.cwd()
const { bedTile, bedsOf } = await import(path.join(web, 'src/lib/map-decks/beds.ts'))
const { mercator, metresPerUnit } = await import(path.join(web, 'src/lib/map-decks/deck-geometry.ts'))
const { deckFootprints } = await import(path.join(web, 'src/lib/map-decks/footprints.ts'))
const { deckReach, raisedTileLabels, stretchFootprints } = await import(path.join(web, 'src/lib/map-decks/bridge-labels.ts'))
const out = path.join(root, 'test/fixtures/parchment/decks')

type Point = [number, number]

function beds() {
  const z = 17
  const end = mercator([-80.8, 35.06])
  const tile = { z, x: Math.floor(end[0] * 2 ** z), y: Math.floor(end[1] * 2 ** z) }
  const dim = 64
  const border = 2
  // A deck running east across the tile's middle, both ends grounded, over ground rising east and falling south.
  const middle: Point = [(tile.x + 0.5) / 2 ** z, (tile.y + 0.5) / 2 ** z]
  const metre = 1 / metresPerUnit(middle[1])
  const at = (east: number, north = 0): Point => [middle[0] + east * metre, middle[1] - north * metre]
  const pixel = ([x, y]: Point): Point => [(x * 2 ** z - tile.x) * dim, (y * 2 ** z - tile.y) * dim]
  const ground = (px: number, py: number) => 100 + 0.35 * (px - 32) - 0.05 * py
  const natural = (p: Point) => ground(...pixel(p))
  const points = [at(-30, 2), at(0, 0), at(30, -2)]
  const chain = { points, grounded: [true, true], layer: 1, width: 10, kind: 'road', edges: [5, 4] }
  const surface = { points, z: [natural(points[0]) - 4, 104, natural(points[2]) + 5], d: [0, 30, 60], width: 10 }
  const all = bedsOf([{ chain, surface }], natural)

  const stride = dim + 2 * border
  const pixels = new Float32Array(stride ** 2)
  const index = (x: number, y: number) => (y + border) * stride + x + border
  for (let y = -border; y < dim + border; y++) for (let x = -border; x < dim + border; x++) pixels[index(x, y)] = ground(x, y)
  const before = pixels.slice()
  const elevation = { dim, border, get: (x: number, y: number) => pixels[index(x, y)], set: (x: number, y: number, v: number) => { pixels[index(x, y)] = v } }
  const changed = all.map((bed: { bounds: unknown }) => bedTile(elevation, [z, tile.x, tile.y], bed.bounds, all))
  const changedPixels: number[][] = []
  for (let y = -border; y < dim + border; y++)
    for (let x = -border; x < dim + border; x++) if (pixels[index(x, y)] !== before[index(x, y)]) changedPixels.push([x, y, pixels[index(x, y)]])
  return { tile, dim, border, stand: { chain, surface }, beds: all, changed, pixels: changedPixels }
}

function bridgeLabels() {
  const surfaceAt = (lng: number, lat: number) => (lng >= 0.001 && lng <= 0.002 && Math.abs(lat) <= 0.00005 ? 20 + (lng - 0.001) * 10_000 + lat * 20_000 : null)
  const deck = { points: [mercator([0.001, 0]), mercator([0.002, 0])], edges: [6, 6] }
  const footprints = deckFootprints([deck])
  const decks = deckReach(footprints)
  const line = (coordinates: number[][]) => ({ type: 'LineString', coordinates })
  const roads = [
    { properties: { class: 'primary', brunnel: 'bridge', oneway: 1 }, geometry: line([[0, 0.00001], [0.0012, 0.00002], [0.003, 0.00001]]) },
    { properties: { class: 'minor' }, geometry: line([[0.0015, -0.001], [0.0015, 0.001]]) },
  ]
  const names = [
    { properties: { name: 'Main St', ref: 'US 1' }, geometry: { type: 'MultiLineString', coordinates: [[[0, 0.00006], [0.003, 0.00006]], [[0.0025, 0], [0.004, 0]]] } },
    { properties: { name: 'Water St' }, geometry: line([[0.0015, -0.001], [0.0015, 0.001]]) },
    { properties: { name: 'Main St', ref: 'US 1' }, geometry: { type: 'MultiLineString', coordinates: [[[0, 0.00006], [0.003, 0.00006]], [[0.0025, 0], [0.004, 0]]] } },
  ]
  const raised = raisedTileLabels(roads, names, decks, surfaceAt)
  return { deck, footprints, roads, names, raised, stretchFootprints: stretchFootprints(raised.transportation) }
}

fs.writeFileSync(path.join(out, 'beds.json'), JSON.stringify(beds()))
fs.writeFileSync(path.join(out, 'bridge_labels.json'), JSON.stringify(bridgeLabels()))
