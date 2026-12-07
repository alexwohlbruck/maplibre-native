// Hooks for render-web-reference.mjs (`--bundle`): the web app's own ObjectLayer, wired as applyObjectLayer in
// maplibre-strategy.ts wires it, for the `setObjects` operation of the objects render tests. Plants hold still and
// arrive whole, as with reduced motion, so the image does not catch one growing in.
import { ObjectLayer } from '../../../../parchment/web/src/lib/map-objects/object-layer'
import { OBJECT_SOLID, OBJECT_SPECS } from '../../../../parchment/web/src/lib/map-objects/object-catalogue'
import { loadModelPack } from '../../../../parchment/web/src/lib/map-objects/model-pack.mjs'
import { objectPalette } from '../../../../parchment/web/src/lib/map-objects/object-palette'
import { DECIDUOUS, MIDSUMMER, seasonRamps } from '../../../../parchment/web/src/lib/map-objects/seasons'
import { OBJECT_FLAT_LAYERS } from '../../../../parchment/web/src/lib/map-style/detail-layers'
import { createBuildingShade, removeBuildingShade, shadowCasters } from '../../../../parchment/web/src/lib/map/lighting/building-shade'

const matchMedia = window.matchMedia.bind(window)
window.matchMedia = ((query: string) =>
  query.includes('prefers-reduced-motion')
    ? ({ matches: true, media: query, addEventListener() {}, removeEventListener() {} } as any)
    : matchMedia(query)) as any

let layer: ObjectLayer | null = null
let ready = true

function firstSymbolLayer(map: any) {
  return map.getStyle().layers.find((l: any) => l.type === 'symbol')?.id
}

// `setShading` as the app turns it on (`createBuildingShade`, the light flavor unless `flavor` says, the objects among its casters), then
// with the test's fields assigned over it.
function setShading(map: any, options: any) {
  if (!options) return removeBuildingShade(map)
  // `flavor` picks the app's tuning and facades; `facades` is native's spelling of that wall shader, already set.
  const { flavor = 'light', facades: _facades, ...fields } = options
  Object.assign(createBuildingShade(map, flavor), fields)
}

export function operation(map: any, [name, options]: [string, any]) {
  if (name === 'setShading') {
    setShading(map, options)
    return true
  }
  if (name !== 'setObjects') return false
  if (layer) shadowCasters.delete(layer)
  if (layer && map.getLayer(layer.id)) map.removeLayer(layer.id)
  layer = null
  for (const id of OBJECT_FLAT_LAYERS) if (map.getLayer(id)) map.setLayerMuted(id, !!options)
  if (!options) return true
  ready = false
  const url = new URL(options.models.replace('local://', '/integration/'), location.href).href
  loadModelPack(url).then((models: any) => {
    const flavor = options.dark ? 'dark' : 'light'
    const seasons = !!options.seasons
    layer = new ObjectLayer(OBJECT_SPECS, models, objectPalette(flavor), {
      id: 'map-objects',
      solid: OBJECT_SOLID,
      seasons: { ramps: seasonRamps(flavor, seasons), deciduous: DECIDUOUS, year: seasons ? options.year : MIDSUMMER },
    })
    const before = options.beforeLayerID && map.getLayer(options.beforeLayerID) ? options.beforeLayerID : firstSymbolLayer(map)
    map.addLayer(layer as any, before)
    layer.setOpacity(options.opacity ?? 1)
    shadowCasters.add(layer)
    ready = true
  })
  return true
}

/** Settled: the models are in, the layer has drawn what it gathered, and the map is idle */
export function settled(map: any) {
  return ready && (!layer || layer.drawn.length > 0) && map.loaded()
}

/** The live layer, for a bundle that wires it to the landmarks */
export const objectLayer = () => layer
