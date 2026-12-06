// Hooks for render-web-reference.mjs (`--bundle`): the web app's own GlobeSky, added as maplibre-strategy.ts adds
// it, for the `setGlobeSky` operation of the globe-sky render tests. Its images come from the test fixtures.
import { GlobeSky } from '../../../../parchment/web/src/lib/map-globe/globe-sky'

const images = ['night-lights', 'milky-way', 'transmittance', 'clouds', 'ocean-mask', 'moon']
let sky: GlobeSky | null = null

export function attach() {
  const fetch = window.fetch.bind(window)
  window.fetch = (input: any, init?: any) => {
    const url = new URL(typeof input === 'string' ? input : input.url, location.href)
    const name = images.find(image => url.pathname.includes(image))
    if (!name) return fetch(input, init)
    return fetch(`/integration/image/globe-sky/${name}.${name === 'transmittance' ? 'png' : 'webp'}`, init)
  }
}

export function operation(map: any, [name, options]: [string, any]) {
  if (name !== 'setGlobeSky') return false
  if (sky && map.getLayer(sky.id)) map.removeLayer(sky.id)
  sky = null
  if (!options) return true
  const date = new Date(options.time)
  sky = new GlobeSky(() => !!options.satellite, () => !!options.hidden, () => date)
  map.addLayer(sky)
  return true
}

// Settled once every image it asked for has faded in and the exposure has eased to its target.
export function settled() {
  if (!sky) return true
  const textures = ['lights', 'galaxy', 'atmosphere', 'clouds', 'ocean', 'moon'].map(key => (sky as any)[key])
  return textures.every(texture => !texture.ready || texture.blend >= 1) && (sky as any).exposure.settled
}
