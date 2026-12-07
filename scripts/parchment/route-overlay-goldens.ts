// Writes test/fixtures/parchment/decks/route_overlay.json from the web's own module (PARCHMENT_WEB, default ../parchment/web): bun scripts/parchment/route-overlay-goldens.ts
import fs from 'node:fs'
import path from 'node:path'

const root = path.resolve(import.meta.dir, '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const { routeOverlay } = await import(path.join(web, 'src/lib/map-decks/baked/route-overlay.ts'))
const { metresPerUnit, unmercator } = await import(path.join(web, 'src/lib/map-decks/deck-geometry.ts'))
const { testSurface } = await import(path.join(web, 'src/test/fixtures/map-decks/deck-surface.ts'))

type Point = [number, number]
const origin: Point = [0.25, 0.4]
const scale = 1 / metresPerUnit(origin[1])
const at = (x: number, y = 0): Point => [origin[0] + x * scale, origin[1] + y * scale]
const surfaces = [
  testSurface([at(0), at(100)], [10, 14], [2, 3], 6, { bias: [0.5, 1.5], lift: [11, 16] }),
  testSurface([at(60, -40), at(60, 40)], [20, 20]),
]
// Metres east of the deck's start: the C++ test measures the same way.
const start = unmercator(at(0))
const measure = ([lng]: [number, number]) => (lng - start[0]) / 360 / scale

const lines = [
  { points: [at(-20), at(30), at(45, 2), at(120)], measure, rides: (s: number) => s < 70 },
  { points: [at(90), at(10)], measure, offset: 1.5 },
  { points: [at(60, -50), at(60, 50)] },
]
const mesh = { position: [], normal: [], color: [], low: [], bias: [], spread: [], lift: [] }
const spans = routeOverlay(mesh, lines, surfaces, origin)
fs.writeFileSync(
  path.join(root, 'test/fixtures/parchment/decks/route_overlay.json'),
  JSON.stringify({
    origin,
    start: start[0],
    scale,
    surfaces,
    lines: lines.map(({ points, offset, rides }, i) => ({ points, measured: i < 2, offset: offset ?? 0, ridesBelow: rides ? 70 : null })),
    spans,
    mesh: Object.fromEntries(Object.entries({ position: mesh.position, color: mesh.color, bias: mesh.bias, spread: mesh.spread, lift: mesh.lift })
      .map(([key, values]) => [key, values.map((v: number) => Number(v.toPrecision(10)))])),
  }),
)
