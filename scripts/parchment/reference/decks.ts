// Hooks for render-web-reference.mjs (`--bundle`): the web app's own BakedBridgeLayer, wired as applyDecks in
// maplibre-strategy.ts wires it, for the `setDecks` operation of the decks render tests.
import { BakedBridgeLayer } from '../../../../parchment/web/src/lib/map-decks/baked/baked-bridge-layer'
import { DECK_PALETTE, hsl, withRouteColors } from '../../../../parchment/web/src/lib/map-decks/deck-palette'
import { distanceAlong } from '../../../../parchment/web/src/lib/guidance/nav-route'
import { isFlatBridge } from '../../../../parchment/web/src/lib/map-decks/flat-bridges'
import { createBuildingShade, removeBuildingShade, shadowCasters } from '../../../../parchment/web/src/lib/map/lighting/building-shade'
import { attachBridgeLabels } from '../../../../parchment/web/src/services/map/bridge-labels.service'
import { raisedSource } from '../../../../parchment/web/src/lib/map-decks/bridge-labels'

let decks: BakedBridgeLayer | null = null
const muted = new Set<string>()
/** The routes laid over the decks, by the GeoJSON source holding each line (`setDeckRoute`'s `source`). */
const routes = new Map<string, { measure?: any; offset?: number; rides?: (s: number) => boolean }>()
let routeColors: { route: string; casing: string } | null = null
/** The road labels raised onto the decks, as maplibre-strategy.ts attaches them, and the deck version they last read. */
let labels: ReturnType<typeof attachBridgeLabels> | null = null
let labelKey: number | null = null

/** The engine's DeckRoute as the web's RouteTrack: measured along the given distances, riding only its spans. */
function track(spec: any) {
  const measured = spec.distances && { points: spec.line.map(([lng, lat]: number[]) => ({ lng, lat })), cumulative: Float64Array.from(spec.distances) }
  return {
    measure: measured ? ([lng, lat]: [number, number], from: number) => distanceAlong(measured, { lng, lat }, from) : undefined,
    offset: spec.offset ?? 0,
    rides: spec.rides?.length ? (s: number) => spec.rides.some(([a, b]: number[]) => s >= a && s <= b) : undefined,
  }
}

/** The style's `parchment:deck-palette` over the light palette, as the engine reads it */
function palette(map: any) {
  const metadata = map.getStyle()?.metadata?.['parchment:deck-palette'] ?? {}
  const colors: any = { ...DECK_PALETTE.light }
  for (const [name, value] of Object.entries(metadata)) colors[name] = typeof value === 'string' ? hsl(value) : value
  return colors
}

function firstSymbolLayer(map: any) {
  return map.getStyle().layers.find((layer: any) => layer.type === 'symbol')?.id
}

function muteFlatBridges(map: any) {
  const covered = !!decks?.covered
  for (const id of map.getLayersOrder()) {
    const layer = map.getLayer(id)
    if (!isFlatBridge({ id, type: layer.type, 'source-layer': layer.sourceLayer } as any)) continue
    if (covered === muted.has(id)) continue
    map.setLayerMuted(id, covered)
    if (covered) muted.add(id)
    else muted.delete(id)
  }
}

export function operation(map: any, [name, options, route]: [string, any, any]) {
  // `setShading` as the app turns it on (`createBuildingShade`, the light flavor), the decks among its casters
  if (name === 'setShading') {
    if (!options) removeBuildingShade(map)
    else {
      const { flavor = 'light', facades: _facades, ...fields } = options
      Object.assign(createBuildingShade(map, flavor), fields)
    }
    return true
  }
  if (name === 'setDeckRoute') {
    if (route) routes.set(route.source, track(route))
    else routes.clear()
    decks?.refreshRoutes()
    return true
  }
  if (name === 'setDeckRouteTravelled') {
    decks?.setTravelled(options)
    return true
  }
  if (name === 'setDeckRouteColors') {
    routeColors = options
    decks?.setPalette(routeColors ? withRouteColors(palette(map), routeColors.route, routeColors.casing) : palette(map))
    return true
  }
  if (name !== 'setDecks') return false
  if (decks) shadowCasters.delete(decks)
  if (decks && map.getLayer(decks.id)) map.removeLayer(decks.id)
  decks = null
  if (!options) return true
  decks = new BakedBridgeLayer({
    profiles: { source: options.detailSourceID, layer: options.deckSourceLayer ?? 'bridge_decks' },
    routes: () => [...routes.keys()],
    track: (source: string) => routes.get(source) ?? null,
    hd: () => options.hdRoads ?? true,
  }, routeColors ? withRouteColors(palette(map), routeColors.route, routeColors.casing) : palette(map))
  decks.setOpacity(options.opacity ?? 1)
  decks.setDrawn(options.drawn ?? true)
  shadowCasters.add(decks)
  decks.onBuilt = () => muteFlatBridges(map)
  labels ??= attachBridgeLabels(map, () => decks && { surfaceAt: (lng, lat) => decks!.surfaceAt(lng, lat), footprints: () => decks!.footprints(), version: decks.version })
  const before = options.beforeLayerID && map.getLayer(options.beforeLayerID) ? options.beforeLayerID : firstSymbolLayer(map)
  map.addLayer(decks as any, before)
  return true
}

/** Settled: the decks cover the view and the map is idle */
function raisingLabels(map: any) {
  const key = decks?.covered ? decks.version : null
  if (key !== labelKey) {
    labelKey = key
    labels?.update()
    return true
  }
  const labelled = map.getStyle().layers.some((layer: any) => layer.type === 'symbol' && layer.source === 'openmaptiles')
  const data = map.getSource(raisedSource('transportation'))?.serialize?.().data
  return labelled && key !== null && !data?.features?.length
}

export function settled(map: any) {
  muteFlatBridges(map)
  if (raisingLabels(map)) return false
  const routing = !!decks && ((decks as any).routeSyncTimer !== undefined || !!(decks as any).routePending || (routes.size > 0 && (decks as any).routeDirty))
  return (!decks || decks.covered) && !routing && map.loaded()
}
