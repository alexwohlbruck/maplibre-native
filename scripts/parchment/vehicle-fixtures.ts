// Writes test/fixtures/vehicle/web.json from the web app's own vehicle meshes and scale, for the VehiclePuck unit tests:
//   cd ../parchment/web && bun ../../maplibre-native/scripts/parchment/vehicle-fixtures.ts
import { writeFileSync } from 'node:fs'
import { vehicleMesh, VERTEX_FLOATS } from '../../../parchment/web/src/lib/guidance/vehicle-models'
import { vehicleScale, type VehicleModel } from '../../../parchment/web/src/lib/guidance/vehicle-indicator'

const models: VehicleModel[] = ['hatchback', 'suv', 'pickup', 'bike']
const out: Record<string, unknown> = {}
for (const model of models) {
  const mesh = vehicleMesh(model)
  let sum = 0
  let weighted = 0
  mesh.vertices.forEach((v, i) => {
    sum += v
    weighted += v * ((i % 97) + 1)
  })
  out[model] = {
    count: mesh.count,
    length: mesh.length,
    width: mesh.width,
    sum,
    weighted,
    head: Array.from(mesh.vertices.slice(0, VERTEX_FLOATS * 3)),
    scales: [[15, 40.73], [17.6, 40.73], [19, 40.73], [21, 40.73], [17, 0], [17, 60]].map(([zoom, lat]) => [zoom, lat, vehicleScale(model, mesh.length, zoom, lat)]),
  }
}
writeFileSync(new URL('../../test/fixtures/vehicle/web.json', import.meta.url), JSON.stringify(out, null, 1) + '\n')
