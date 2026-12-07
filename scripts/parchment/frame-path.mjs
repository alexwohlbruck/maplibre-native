#!/usr/bin/env node
// Writes a render test that flies a camera path over the app's full scene, for profiling the frame time
// (see FORK.md, "Frame time"): the style, with the controls' terrain, 3D buildings, shading, objects, landmarks and
// decks, and one still render per frame of the path.
//
//   node scripts/parchment/frame-path.mjs --style charlotte.json --controls controls.json \
//        --shading shading.json --models objects.pack --out /tmp/frame-path [--frames 120] [--quality high]
//
// Then fill its tile cache once online and profile offline:
//
//   mbgl-render-test-runner -p /tmp/frame-path/manifest.json -o     # online, fills /tmp/frame-path/cache.db
//   mbgl-render-test-runner -p /tmp/frame-path/manifest.json        # offline, from the cache
import fs from 'node:fs'
import path from 'node:path'
import { parseArgs } from 'node:util'

const { values: args } = parseArgs({
  options: {
    style: { type: 'string' },
    controls: { type: 'string' },
    shading: { type: 'string' },
    models: { type: 'string' },
    out: { type: 'string' },
    frames: { type: 'string', default: '120' },
    quality: { type: 'string' },
    center: { type: 'string', default: '-80.8431,35.2271' },
    'no-terrain': { type: 'boolean', default: false },
    'no-3d': { type: 'boolean', default: false },
    continuous: { type: 'boolean', default: false },
  },
})
for (const name of ['style', 'controls', 'shading', 'models', 'out']) {
  if (!args[name]) throw new Error(`--${name} is required`)
}

const style = JSON.parse(fs.readFileSync(args.style, 'utf8'))
const controls = JSON.parse(fs.readFileSync(args.controls, 'utf8'))
const shading = JSON.parse(fs.readFileSync(args.shading, 'utf8'))
const frames = Number(args.frames)
const [lng, lat] = args.center.split(',').map(Number)

if (!args['no-terrain']) {
  const { sourceId, source, terrain } = controls.terrain3d
  style.sources[sourceId] = source
  style.terrain = terrain
}
const buildings = style.layers.find((layer) => layer.id === controls.buildings3d.layer)
if (buildings && !args['no-3d']) Object.assign((buildings.paint ??= {}), controls.buildings3d.on)

const operations = [['setCenterClampedToGround', true]]
if (!args['no-3d']) {
  operations.push(
    ['setShading', shading],
    ['setObjects', { models: 'local://objects.pack', reducedMotion: true }],
    ['setLandmarks', { sourceID: controls.landmarks.sourceId, sourceLayer: controls.landmarks.sourceLayer }],
    ['setDecks', { detailSourceID: controls.decks.detailSource, deckSourceLayer: controls.decks.deckSourceLayer, drawn: true }],
  )
}
if (args.quality) operations.push(['setRenderQuality', args.quality])

// z16 to 18 at pitch 60, the bearing swinging from -30 to 30, drifting north-east across uptown
for (let i = 0; i < frames; i++) {
  const t = frames > 1 ? i / (frames - 1) : 0
  operations.push(
    ['setCenter', [lng + 0.004 * t, lat + 0.003 * t]],
    ['setZoom', 16 + 2 * t],
    ['setPitch', 60],
    ['setBearing', -30 + 60 * t],
    ['wait'],
  )
}

style.metadata = {
  ...style.metadata,
  test: {
    width: 393,
    height: 852,
    pixelRatio: 2,
    centerClampedToGround: true,
    ...(args.continuous && { mapMode: 'continuous' }),
    operations,
  },
}
style.center = [lng, lat]
style.zoom = 16
style.pitch = 60
style.bearing = -30

const testDir = path.join(args.out, 'tests', 'frame-path')
fs.mkdirSync(testDir, { recursive: true })
fs.writeFileSync(path.join(testDir, 'style.json'), JSON.stringify(style))
fs.copyFileSync(args.models, path.join(args.out, 'objects.pack'))
fs.writeFileSync(
  path.join(args.out, 'manifest.json'),
  JSON.stringify({ base_test_path: '.', cache_path: 'cache.db', expectation_paths: [], ignore_paths: [], probes: [] }, null, 2),
)
console.log(`${frames} frames written to ${testDir}`)
