// Hooks for render-web-reference.mjs (`--bundle`): the web fork's own `Map.setShading`, with the web app's facade wall
// shader for `facades`, as building-shade.ts sets it, for the `setShading` operation of the shading render tests.
import { facadeWallShader } from '../../../../parchment/web/src/lib/map/lighting/facade-shader'

const FACADE_DEFAULTS = { glass: [0.55, 0.7, 0.86], glassMix: 0.6, night: 0, windowLight: [1, 0.82, 0.56], windowGlow: 1, litScale: 0 }

export function operation(map: any, [name, options]: [string, any]) {
  if (name !== 'setShading') return false
  if (!options) {
    map.setShading(null)
    return true
  }
  const { facades, visibilityPitchRamp, ...fields } = options
  const shading: any = { ...fields }
  if (facades) shading.wallShader = facadeWallShader({ ...FACADE_DEFAULTS, ...facades } as any)
  if (visibilityPitchRamp) {
    const [from, to] = visibilityPitchRamp
    const visibility = fields.visibility ?? 1
    shading.visibility = (pitch: number) => {
      const t = Math.min(Math.max((pitch - from) / (to - from), 0), 1)
      return visibility * t * t * (3 - 2 * t)
    }
  }
  map.setShading(shading)
  return true
}
