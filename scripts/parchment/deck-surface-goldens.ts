// Writes test/fixtures/parchment/decks/deck_surface.json from the web's own module (PARCHMENT_WEB, default ../parchment/web): bun scripts/parchment/deck-surface-goldens.ts
import fs from 'node:fs'
import path from 'node:path'

const root = path.resolve(import.meta.dir, '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const { standing, onOwnDeck, underWay, runsWith } = await import(path.join(web, 'src/lib/map-decks/deck-surface.ts'))
const { along, boundsOf, densify, metresPerUnit } = await import(path.join(web, 'src/lib/map-decks/deck-geometry.ts'))
const { testSurface } = await import(path.join(web, 'src/test/fixtures/map-decks/deck-surface.ts'))

type Point = [number, number]
const origin: Point = [0.2789, 0.4012]
const M = 1 / metresPerUnit(origin[1])
const at = (x: number, y = 0): Point => [origin[0] + x * M, origin[1] + y * M]

// A sloping deck with its drawn top, a higher one crossing it, and a flat pair crossing without tops.
const sloped = testSurface([at(0), at(100)], [10, 14], [2, 3], 6, { bias: [0.5, 1.5], lift: [11, 16] })
const crossing = testSurface([at(50, -50), at(50, 50)], [18, 18])
const flat = (points: Point[], height: number, width: number) => {
  const dense = densify(points, 6)
  return { points: dense, z: dense.map(() => height), d: along(dense), width }
}
const lower = flat([at(0, 120), at(200, 120)], 8, 20)
const upper = flat([at(100, 60), at(100, 180)], 16, 30)
const surfaces = [sloped, crossing, lower, upper]

const chainOf = (points: Point[], edges: [number, number]) => ({ points, layer: 1, width: 10, kind: 'road', grounded: [true, true], edges })
const stands = [
  { chain: chainOf(sloped.points, [6, 6]), surface: sloped },
  { chain: chainOf(crossing.points, [6, 6]), surface: crossing },
  { chain: chainOf(lower.points, [10, 10]), surface: { ...lower, bounds: boundsOf(lower.points, 11), ground: lower.z.map(() => 1) } },
]

const grid: Point[] = []
for (let x = -10; x <= 210; x += 11) for (let y = -60; y <= 190; y += 12.5) grid.push(at(x, y))
const alongs: Array<Point | null> = [null, [1, 0], [0, 1]]

const ways = [
  { points: [at(0, 20), at(100, 20)], half: 5, bounds: boundsOf([at(0, 20), at(100, 20)], 8) },
  { points: [at(150, -40), at(150, 60)], half: 1, bounds: boundsOf([at(150, -40), at(150, 60)], 3) },
]

const lines: Point[][] = [
  densify([at(-10), at(110)], 3),
  densify([at(50, -60), at(50, 60)], 3),
  densify([at(100, 190), at(100, 125), at(80, 120), at(200, 120)], 3),
  densify([at(0, 126), at(200, 126)], 3),
]
const rings: Point[][] = [[at(99.8, 116), at(99.8, 124), at(100.2, 124), at(100.2, 116), at(99.8, 116)]]
const options = [{}, { across: true }, { centred: true }]

const hit = (h: any) => h && [h.deck, h.distance, h.z, h.segment, h.t]
const golden = {
  surfaces,
  stands,
  ways,
  grid,
  standing: alongs.map(a => ({ along: a, results: grid.map(p => standing(stands, p, a ?? undefined)) })),
  underWay: alongs.map(a => ({ along: a, results: grid.map(p => underWay(ways, p, a ?? undefined)) })),
  runsWith: grid.map(p => runsWith(ways, p, [1, 0], 1)),
  onOwnDeck: { lines, rings, results: options.map(o => {
    const r = onOwnDeck(lines, rings, surfaces, o)
    return { options: o, lines: r.lines, rings: r.rings, under: { lines: r.under.lines.map((l: any[]) => l.map(hit)), rings: r.under.rings.map((l: any[]) => l.map(hit)) } }
  }) },
}
fs.writeFileSync(path.join(root, 'test/fixtures/parchment/decks/deck_surface.json'), JSON.stringify(golden))
