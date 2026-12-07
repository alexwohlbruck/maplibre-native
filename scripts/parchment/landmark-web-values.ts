// Writes test/fixtures/landmarks/web-values.json: the web app's landmark code run on the render tests' models and on
// the ground cases of its own tests, for the `Landmark*` unit tests to hold the native port to.
//   bun scripts/parchment/landmark-web-values.ts
// Needs Parchment's web app (`PARCHMENT_WEB`, default ../parchment/web).
import fs from 'node:fs'
import path from 'node:path'

const root = path.resolve(import.meta.dir, '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const lib = path.join(web, 'src/lib/map-objects')
const { parseGlb, poseGlb } = await import(path.join(lib, 'glb.mjs'))
const { planCoverage, coveredNear } = await import(path.join(lib, 'landmarks/landmark-coverage.ts'))
const { groundContacts, modelGround, groundModel, elevationGround } = await import(path.join(lib, 'landmarks/landmark-ground.ts'))
const { batchPrimitives } = await import(path.join(lib, 'landmarks/landmark-batches.ts'))
const { standingSurface, surfaceHeight } = await import(path.join(lib, 'landmarks/landmark-surfaces.ts'))
const { neonHalos, packHalos } = await import(path.join(lib, 'landmarks/neon-halos.ts'))
const { insideFootprint, groundGrid, materialRole, isWindow } = await import(path.join(lib, 'landmarks/landmarks.ts'))
const { placementKey } = await import(path.join(lib, 'landmarks/landmark-tiles.ts'))
const { landmarkPools, landmarkGlows } = await import(path.join(lib, 'landmarks/landmark-lights.ts'))

const models = path.join(root, 'metrics/integration/models/landmarks')
const out: any = { models: {}, ground: [] }
const round = (v: number) => Math.round(v * 1e6) / 1e6

for (const file of fs.readdirSync(models).filter(f => f.endsWith('.glb')).sort()) {
  const bytes = fs.readFileSync(path.join(models, file))
  const glb = parseGlb(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength), { animation: true })
  const footprint = { minX: glb.min[0], maxX: glb.max[0], minZ: glb.min[2], maxZ: glb.max[2] }
  const coverage = planCoverage(glb, poseGlb(glb, 0))
  const covered = coverage.sums[coverage.sums.length - 1]
  const surface = standingSurface(glb.primitives)
  const samples: Array<[number, number, number | null]> = []
  for (let i = 0; i <= 8; i++)
    for (let j = 0; j <= 8; j++) {
      const x = footprint.minX + ((footprint.maxX - footprint.minX) * i) / 8
      const z = footprint.minZ + ((footprint.maxZ - footprint.minZ) * j) / 8
      samples.push([x, z, surface ? surfaceHeight(surface, x, z) : null])
    }
  const near: Array<[number, number, boolean]> = []
  for (let i = -1; i <= 9; i++) {
    const x = footprint.minX + ((footprint.maxX - footprint.minX) * i) / 8
    const z = (footprint.minZ + footprint.maxZ) / 2
    near.push([x, z, coveredNear(coverage, x, z, 1.5)])
  }
  const landmark = { id: file, model: file, lng: -73.98, lat: 40.75, bearing: 29, scale: 1 }
  // A square around the anchor and one reaching past the model, in degrees.
  const square = (half: number) => {
    const k = Math.cos((40.75 * Math.PI) / 180) * 111320
    return [[[-half / k, -half / 110574], [half / k, -half / 110574], [half / k, half / 110574], [-half / k, half / 110574], [-half / k, -half / 110574]]
      .map(([dx, dy]) => [-73.98 + dx, 40.75 + dy])]
  }
  const pose = glb.animation ? poseGlb(glb, 1.25) : null
  out.models[file] = {
    min: glb.min.map(round),
    max: glb.max.map(round),
    primitives: glb.primitives.length,
    nodes: glb.primitives.map((p: any) => p.node),
    animated: !!glb.animation,
    pose: pose ? Object.fromEntries([...pose].map(([k, m]: any) => [k, Array.from(m as Float32Array).map(round)])) : null,
    coverage: { cell: round(coverage.cell), cols: coverage.cols, rows: coverage.rows, covered },
    near,
    contacts: groundContacts(glb.primitives, footprint).map((c: number[]) => c.map(round)),
    batches: batchPrimitives(glb.primitives).map((b: any) => ({ primitives: b.primitives.length, vertices: b.position.length / 3, indices: b.index.length, opacity: round(b.opacity), floodlight: !!b.floodlight, uv: !!b.uv })),
    surface: samples.map(([x, z, y]) => [round(x), round(z), y === null ? null : round(y)]),
    halos: Array.from(packHalos(neonHalos(glb.primitives)) as Float32Array).map(round),
    pools: Array.from(landmarkPools(glb.primitives, neonHalos(glb.primitives)) as Float32Array).map(round),
    glows: Array.from(landmarkGlows(glb.primitives) as Float32Array).map(round),
    kind: glb.primitives.some((p: any) => isWindow(p.material)) ? 'building' : 'other',
    roles: glb.primitives.map((p: any) => materialRole(p.material)),
    inside: { small: insideFootprint(landmark, coverage, square(2)), large: insideFootprint(landmark, coverage, square(400)) },
    grid: groundGrid(landmark, footprint).slice(0, 3).map((p: number[]) => p.map(v => Math.round(v * 1e9) / 1e9)),
    key: placementKey(landmark),
  }
}

// The ground cases of landmark-ground.test.ts, and groundModel on them.
const dem = (x: number) => 190 + x * 0.1
const coaster = () => {
  const contacts: number[][] = []
  for (let x = 0; x <= 200; x += 4) contacts.push([x, dem(x) - 190 - 1, 0], [x + 2, 30, 0])
  return { contacts, raw: contacts.map(([x]) => dem(x)) }
}
const building = () => {
  const contacts: number[][] = []
  for (let x = 0; x <= 60; x += 2) contacts.push([x, 0, 0], [x, 0, 40])
  for (let x = 10; x <= 50; x += 2) contacts.push([x, 25, 20])
  return { contacts, raw: contacts.map(([x]) => dem(x)) }
}
for (const [name, make, scale] of [['coaster', coaster, 1], ['building', building, 1], ['coaster-half', () => {
  const { contacts, raw } = coaster()
  return { contacts: contacts.map(c => c.map(v => v * 2)), raw }
}, 0.5]] as const) {
  const { contacts, raw } = (make as any)()
  const ground = modelGround(contacts, raw, scale)
  const heights = Array.from({ length: 49 }, (_, i) => (i % 7 === 3 ? 0 : 190 + (i % 7) * 1.5 + Math.floor(i / 7) * 0.7) * 1.5)
  const grounded = groundModel(heights, 1.5, ground, scale, 0.3, heights.map(h => h / 1.5 - 0.2), [])
  out.ground.push({ name, contacts, raw, scale, model: ground, heights, grounded: { lowest: round(grounded.lowest), offset: round(grounded.offset), ground: Array.from(grounded.ground as Float32Array).map(round) } })
}
out.elevation = [[0, 1, false], [-4, 2, false], [6, 1, true]].map(([e, s, t]) => ({ e, s, t, ...elevationGround(e as number, s as number, t as boolean) }))

const file = path.join(root, 'test/fixtures/landmarks/web-values.json')
fs.mkdirSync(path.dirname(file), { recursive: true })
fs.writeFileSync(file, JSON.stringify(out))
console.log('wrote', file, Object.keys(out.models).length, 'models')
