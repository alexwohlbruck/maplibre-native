// Hooks for render-web-reference.mjs (`--bundle`): the web app's own LandmarkLayer, wired as applyLandmarks in
// maplibre-strategy.ts wires it, for the `setLandmarks` operation of the landmarks render tests. Moving parts hold
// still at t = 0, as with reduced motion. On terrain the app's own TerrainCarver fills the ground under them, and
// `waitForFills` (reference only) holds the image until that many fills are carved.
import { LandmarkLayer, type Replaced } from '../../../../parchment/web/src/lib/map-objects/landmarks/landmark-layer'
import { TerrainCarver } from '../../../../parchment/web/src/lib/map-terrain/terrain-carver'
import { landmarkFlavor, REPLACEABLE_SOURCE_LAYERS, REPLACED_STATE, replacedIds } from '../../../../parchment/web/src/lib/map-objects/landmarks/landmarks'
import { BUILDING_3D_TILES } from '../../../../parchment/web/src/lib/map-style/detail-layers'
import { createBuildingShade, removeBuildingShade, shadowCasters } from '../../../../parchment/web/src/lib/map/lighting/building-shade'

const matchMedia = window.matchMedia.bind(window)
window.matchMedia = ((query: string) =>
  query.includes('prefers-reduced-motion')
    ? ({ matches: true, media: query, addEventListener() {}, removeEventListener() {} } as any)
    : matchMedia(query)) as any

const LAYER_ID = 'map-landmarks'

let layer: LandmarkLayer | null = null
/** Whether the live layer has reported what it replaces since it was added. */
let reported = false
/** Fills to wait for before the image is taken. */
let waitForFills = 0
const replacedFeatures = new Map<string, Set<string | number>>()

function firstSymbolLayer(map: any) {
  return map.getStyle().layers.find((l: any) => l.type === 'symbol')?.id
}

// `setShading` as the app turns it on (`createBuildingShade`, the light flavor unless `flavor` says, the landmarks among its casters), then
// with the test's fields assigned over it.
function setShading(map: any, options: any) {
  if (!options) return removeBuildingShade(map)
  // `flavor` picks the app's tuning and facades; `facades` is native's spelling of that wall shader, already set.
  const { flavor = 'light', facades: _facades, ...fields } = options
  Object.assign(createBuildingShade(map, flavor), fields)
}

/** The strategy's `markFeatures`: set a feature state on the ids each replaceable source-layer carries, clear the rest. */
function markFeatures(map: any, state: string, marked: Map<string, Set<string | number>>, idsIn: (sourceLayer: string) => Array<string | number>) {
  const held = new Map<string, { source: string; sourceLayer: string }>()
  for (const id of map.getLayersOrder()) {
    const l = map.getLayer(id)
    if (l?.sourceLayer && REPLACEABLE_SOURCE_LAYERS.includes(l.sourceLayer)) held.set(`${l.source}|${l.sourceLayer}`, { source: l.source, sourceLayer: l.sourceLayer })
  }
  for (const [key, { source, sourceLayer }] of held) {
    const before = marked.get(key) ?? new Set()
    const now = new Set(idsIn(sourceLayer))
    for (const id of now) if (!before.has(id)) map.setFeatureState({ source, sourceLayer, id }, { [state]: true })
    for (const id of before) if (!now.has(id)) map.removeFeatureState({ source, sourceLayer, id }, state)
    marked.set(key, now)
  }
}

/** The strategy's `buildingSources`: every source and source-layer the style draws buildings from. */
function buildingSources(map: any): Array<{ source: string; sourceLayer: string }> {
  const seen = new Map<string, { source: string; sourceLayer: string }>()
  for (const l of map.getStyle()?.layers ?? []) {
    const sourceLayer = l['source-layer']
    if (sourceLayer === 'building' || sourceLayer === BUILDING_3D_TILES) seen.set(`${l.source}/${sourceLayer}`, { source: l.source, sourceLayer })
  }
  return [...seen.values()]
}

export function operation(map: any, [name, options]: [string, any]) {
  if (name === 'setShading') {
    setShading(map, options)
    return true
  }
  if (name !== 'setLandmarks') return false
  if (layer) {
    shadowCasters.delete(layer)
    if (map.getLayer(layer.id)) map.removeLayer(layer.id)
  }
  layer = null
  reported = false
  if (!options) return true
  const next: LandmarkLayer = new LandmarkLayer({
    id: LAYER_ID,
    source: options.sourceID,
    sourceLayer: 'landmarks',
    modelUrl: file => new URL(options.modelURL.replace('{file}', file).replace('local://', '/integration/'), location.href).href,
    flavor: landmarkFlavor(options.dark ? 'dark' : 'light'),
    onReplace: (replaced: Replaced) => {
      if (layer !== next) return
      markFeatures(map, REPLACED_STATE, replacedFeatures, sourceLayer => replacedIds(sourceLayer, replaced.refs, replaced.featureIds))
      reported = true
    },
    buildings: buildingSources(map),
    carver: map.getTerrain() ? new TerrainCarver(() => map) : undefined,
  })
  layer = next
  waitForFills = options.waitForFills ?? 0
  next.setOpacity(options.opacity ?? 1)
  shadowCasters.add(next)
  map.addLayer(next as any, firstSymbolLayer(map))
  return true
}

/** Every placement's model, and its detail model where it is close enough for it, on the GPU (or failed). */
function uploaded(l: any) {
  const done = (file: string) => {
    const model = l.models.get(file)
    return !!model && (!!model.batches || !!model.failed)
  }
  return l.placements.every((p: any) => done(p.model) && (!p.detailed || done(p.detail.model)))
}

/** Settled: the models are in and uploaded, the replaced buildings have been reported, no gather is pending, and the map is idle */
export function settled(map: any) {
  const l = layer as any
  return (!l || (reported && !l.scheduled && uploaded(l) && l.fills.size >= waitForFills)) && map.loaded()
}

/** The live layer, for a bundle that wires it to the objects */
export const landmarkLayer = () => layer
