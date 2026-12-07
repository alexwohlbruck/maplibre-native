// Hooks for render-web-reference.mjs (`--bundle`): the web app's own TunnelLayer, TerrainCarver and fine terrain,
// wired as maplibre-strategy.ts wires them, for the `setTunnels` operation of the tunnels render tests.
import { TunnelLayer } from '../../../../parchment/web/src/lib/map-tunnels/tunnel-layer'
import { TerrainCarver } from '../../../../parchment/web/src/lib/map-terrain/terrain-carver'
import { FineTerrain } from '../../../../parchment/web/src/lib/map-style/fine-terrain'
import { DECK_PALETTE } from '../../../../parchment/web/src/lib/map-decks/deck-palette'
import { FINE_TERRAIN_PROTOCOL, FINE_TERRAIN_TILES, TERRAIN_TILES } from '../../../../parchment/web/src/lib/map-style/terrain'
import { createBuildingShade, removeBuildingShade, shadowCasters } from '../../../../parchment/web/src/lib/map/lighting/building-shade'

const fineTerrain = new FineTerrain()
let carver: TerrainCarver | null = null
let tunnels: TunnelLayer | null = null
/** The DEM source's own tiles, which the fine terrain is read from */
let rawTiles = ''

/** The terrain source served through the fine terrain, as the web app serves it */
export function style(spec: any) {
  const source = spec.sources[spec.terrain.source]
  rawTiles = source.tiles[0]
  source.tiles = [FINE_TERRAIN_TILES]
  source.maxzoom = source['parchment:fine-maxzoom'] ?? source.maxzoom
  delete source['parchment:fine-maxzoom']
  return spec
}

export function attach(map: any, maplibregl: any) {
  maplibregl.addProtocol(FINE_TERRAIN_PROTOCOL, async (params: any) => ({ data: await fineTerrain.tile(params.url) }))
  const fetch = window.fetch.bind(window)
  const [prefix] = TERRAIN_TILES.split('{z}')
  window.fetch = (input: any, init?: any) => {
    const url = typeof input === 'string' ? input : input.url
    if (!url.startsWith(prefix)) return fetch(input, init)
    const [z, x, y] = url.slice(prefix.length).split('.')[0].split('/')
    return fetch(rawTiles.replace('{z}', z).replace('{x}', x).replace('{y}', y), init)
  }
  carver = new TerrainCarver(() => map, (areas, owner) => fineTerrain.focus(areas, owner))
}

export function operation(map: any, [name, options]: [string, any]) {
  // `setShading` as the app turns it on (`createBuildingShade`, the light flavor), the walls among its casters
  if (name === 'setShading') {
    if (!options) removeBuildingShade(map)
    else {
      const { flavor = 'light', facades: _facades, ...fields } = options
      Object.assign(createBuildingShade(map, flavor), fields)
    }
    return true
  }
  if (name !== 'setTunnels') return false
  if (tunnels) shadowCasters.delete(tunnels)
  if (tunnels && map.getLayer(tunnels.id)) map.removeLayer(tunnels.id)
  tunnels = null
  if (!options) return true
  // Each colour unset takes the style's deck palette, then the light one, as the engine does
  const metadata = map.getStyle()?.metadata ?? {}
  const styled = { ...DECK_PALETTE.light, ...metadata['parchment:deck-palette'] }
  const color = (name: string) => (options.palette?.[name] ?? styled[name]).slice(0, 3)
  const palette = { surface: color('surface'), concrete: color('concrete'), parapet: color('parapet') }
  tunnels = new TunnelLayer({ tiles: options.tunnelCutsURL }, palette as any, { terrain: fineTerrain, carver: carver! })
  const anchor = metadata['parchment:object-anchor']
  const before = [options.beforeLayerID, anchor].find(id => id && map.getLayer(id))
  map.addLayer(tunnels as any, before)
  shadowCasters.add(tunnels)
  return true
}

/** Settled: the cut tiles read and built, every terrain tile carved with the current carvings, and the map idle */
export function settled(map: any) {
  const layer = tunnels as any
  const built = !layer || (!layer.reading.size && !layer.pending && !layer.scheduled)
  const carved = !carver || carver.tiles().filter((t: any) => t.dem).every((t: any) => carver!.current(t.dem))
  return built && carved && map.loaded()
}
