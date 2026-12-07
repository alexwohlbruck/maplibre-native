// Hooks for render-web-reference.mjs (`--bundle`): the web app's own guidance VehicleLayer, added as
// useGuidanceVehicle.ts adds it, for the `setVehiclePuck` operation of the vehicle-puck render tests.
import { VehicleLayer, VEHICLE_LAYER_ID, type VehiclePose } from '../../../../parchment/web/src/services/guidance/vehicle-layer'

let pose: { lng: number; lat: number; bearing: number; elevation?: number; lift: number } | null = null
let layer: VehicleLayer | null = null

export function operation(map: any, [name, spec]: [string, any]) {
  if (name !== 'setVehiclePuck') return false
  if (!spec) {
    if (map.getLayer(VEHICLE_LAYER_ID)) map.removeLayer(VEHICLE_LAYER_ID)
    pose = null
    return true
  }
  pose = { lng: spec.position[0], lat: spec.position[1], bearing: spec.bearing ?? 0, elevation: spec.elevation, lift: spec.lift ?? 0 }
  if (!layer) {
    layer = new VehicleLayer((out: VehiclePose) => {
      if (!pose) return false
      out.lng = pose.lng
      out.lat = pose.lat
      out.bearing = pose.bearing
      const ground = map.getTerrain?.() ? map.queryTerrainElevation?.([pose.lng, pose.lat]) ?? 0 : 0
      out.elevation = pose.elevation ?? ground + pose.lift
      return true
    })
  }
  layer.setVehicle(spec.model ?? 'hatchback', spec.color ?? '#007aff')
  if (!map.getLayer(VEHICLE_LAYER_ID)) map.addLayer(layer)
  map.triggerRepaint()
  return true
}
