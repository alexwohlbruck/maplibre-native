// Hooks for render-web-reference.mjs (`--bundle`): the web app's own BakedBridgeLayer, wired as applyDecks in
// maplibre-strategy.ts wires it, for the `setDecks` operation of the decks render tests.
import { BakedBridgeLayer } from '../../../../parchment/web/src/lib/map-decks/baked/baked-bridge-layer'
import { DECK_PALETTE, hsl } from '../../../../parchment/web/src/lib/map-decks/deck-palette'
import { isFlatBridge } from '../../../../parchment/web/src/lib/map-decks/flat-bridges'

let decks: BakedBridgeLayer | null = null
const muted = new Set<string>()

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

export function operation(map: any, [name, options]: [string, any]) {
  if (name !== 'setDecks') return false
  if (decks && map.getLayer(decks.id)) map.removeLayer(decks.id)
  decks = null
  if (!options) return true
  decks = new BakedBridgeLayer({
    profiles: { source: options.detailSourceID, layer: options.deckSourceLayer ?? 'bridge_decks' },
    routes: () => [],
    track: () => null,
    hd: () => options.hdRoads ?? true,
  }, palette(map))
  decks.setOpacity(options.opacity ?? 1)
  decks.setDrawn(options.drawn ?? true)
  decks.onBuilt = () => muteFlatBridges(map)
  const before = options.beforeLayerID && map.getLayer(options.beforeLayerID) ? options.beforeLayerID : firstSymbolLayer(map)
  map.addLayer(decks as any, before)
  return true
}

/** Settled: the decks cover the view and the map is idle */
export function settled(map: any) {
  muteFlatBridges(map)
  return (!decks || decks.covered) && map.loaded()
}
