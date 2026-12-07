// Hooks for render-web-reference.mjs (`--bundle`): the landmarks and the objects together, wired as
// maplibre-strategy.ts wires them: the objects stand on the landmarks' lawns (`landmarkAt` → `standOn`), and stand
// again when those change (`onSurfaces` → `regather`).
import * as landmarks from './landmarks'
import * as objects from './objects'

let wired: [unknown, unknown] | null = null

function wire() {
  const l = landmarks.landmarkLayer() as any
  const o = objects.objectLayer() as any
  if (!l || !o || (wired?.[0] === l && wired[1] === o)) return
  o.landmarkAt = (lng: number, lat: number) => l.standOn(lng, lat)
  l.options.onSurfaces = () => o.regather()
  o.regather()
  wired = [l, o]
}

export function operation(map: any, op: [string, any]) {
  const ran = landmarks.operation(map, op) || objects.operation(map, op)
  wire()
  return ran
}

export function settled(map: any) {
  wire()
  const o = objects.objectLayer() as any
  const gathering = !!o && (o.scheduled || o.gathering || o.needsGather)
  return !!wired && !gathering && landmarks.settled(map) && objects.settled(map)
}
