#!/usr/bin/env node
// Renders render tests with the web fork, in headless Chromium, and writes each test's expected.png.
//
//   node scripts/parchment/render-web-reference.mjs [--bundle hooks.ts] metrics/integration/render-tests/<group>/<test> [...]
//
// The web fork is the copy Parchment's web app installs (`PARCHMENT_WEB`, default ../parchment/web), with its
// Playwright. `local://` URLs are served from the flat fixtures in metrics/integration, or else from cache-style.db
// (the glyphs). Supports the test metadata `width`, `height`, `pixelRatio`, `maxPitch`, `centerClampedToGround` and `drapeBeneath`
// (the web app's map option; off by default, as in GL JS).
// Operations are run only with `--bundle`: a module of the web app's own code (bundled with bun, `maplibre-gl` left
// to the page's) that may export `style(spec)` to rewrite the style, `attach(map, maplibregl)` before it loads,
// `operation(map, op)` returning whether it ran an operation, and `settled(map)`. `["wait"]` and the end of the
// operations wait for the map to be idle and `settled` to hold twice running, so the web's timers have fired
// (scripts/parchment/reference/). The web's module workers are bundled from its sources when the page asks for
// them.
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import zlib from 'node:zlib'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const dist = path.join(web, 'node_modules/maplibre-gl/dist')
const { chromium } = await import(path.join(web, 'node_modules/playwright/index.mjs'))
const integration = path.join(root, 'metrics/integration')
const origin = 'http://ref.local'

const mime = { '.mjs': 'text/javascript', '.js': 'text/javascript', '.json': 'application/json', '.png': 'image/png',
  '.pbf': 'application/x-protobuf', '.mvt': 'application/x-protobuf', '.webp': 'image/webp' }

const args = process.argv.slice(2)
const bundleAt = args.indexOf('--bundle')
let bundle = null
if (bundleAt >= 0) {
  bundle = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'web-reference-')), 'bundle.js')
  build(path.resolve(args[bundleAt + 1]), bundle)
  args.splice(bundleAt, 2)
}

function build(entry, outfile) {
  execFileSync('bun', ['build', entry, '--outfile', outfile, '--format', 'esm', '--target', 'browser', '--external', 'maplibre-gl',
    '--define', 'import.meta.env.DEV=false'], { cwd: web, stdio: 'inherit' })
}

// A fixture that is not on disk is read from the render tests' cache (cache-style.db), as Native's runner does: the
// glyphs, for one, are only there.
function cached(relative) {
  const url = 'http://' + relative.split('/').map(encodeURIComponent).join('/')
  const row = execFileSync('sqlite3', [path.join(root, 'metrics/cache-style.db'),
    `select compressed, hex(data) from resources where url like '${url.replaceAll("'", "''")}'`], { encoding: 'utf8', maxBuffer: 1 << 26 }).trim()
  if (!row) return null
  const [compressed, hex] = row.split('|')
  const data = Buffer.from(hex, 'hex')
  return compressed === '1' ? zlib.inflateSync(data) : data
}

// The web's workers (`new Worker(new URL('./name.ts', import.meta.url))`), bundled from its sources on request
const workers = new Map()
function worker(name) {
  if (!workers.has(name)) {
    const source = execFileSync('find', [path.join(web, 'src'), '-name', name], { encoding: 'utf8' }).split('\n')[0]
    const outfile = source && path.join(path.dirname(bundle), `${name}.js`)
    if (source) build(source, outfile)
    workers.set(name, outfile || null)
  }
  return workers.get(name)
}

const page = (style, test) => `<!doctype html><html><head><style>html,body{margin:0}</style>
<script type=importmap>{ "imports": { "maplibre-gl": "/maplibre/maplibre-gl.mjs" } }</script></head><body>
<div id=map style="width:${test.width}px;height:${test.height}px"></div>
<script type=module>
import * as maplibregl from '/maplibre/maplibre-gl.mjs'
const hooks = ${bundle ? "await import('/bundle.js')" : '{}'}
const map = new maplibregl.Map({ container: 'map', style: hooks.style ? hooks.style(${JSON.stringify(style)}) : ${JSON.stringify(style)},
  interactive: false, attributionControl: false, fadeDuration: 0, pixelRatio: ${test.pixelRatio ?? 1},
  canvasContextAttributes: { preserveDrawingBuffer: true }, centerClampedToGround: ${test.centerClampedToGround ?? true},
  drapeBeneath: ${test.drapeBeneath ?? false}, maxPitch: ${test.maxPitch ?? 60} })
map.on('error', e => console.log('maperror', e.error?.message))
hooks.attach?.(map, maplibregl)
const idle = () => new Promise(r => map.once('idle', r))
const frames = n => new Promise(r => { const step = () => (n-- <= 0 ? r() : requestAnimationFrame(step)); step() })
const settle = async () => {
  for (let i = 0, held = 0; i < 200 && held < 2; i++) {
    map.triggerRepaint()
    await idle()
    await frames(3)
    held = (hooks.settled ? hooks.settled(map) : map.loaded()) ? held + 1 : 0
  }
}
await new Promise(r => (map.loaded() ? r() : map.once('load', r)))
if (hooks.operation) {
  for (const op of ${JSON.stringify(test.operations ?? [])}) {
    if (op[0] === 'wait') await settle()
    else if (!hooks.operation(map, op)) console.log('unknown operation', op[0])
  }
}
await settle()
window.__png = map.getCanvas().toDataURL('image/png')
</script></body></html>`

const browser = await chromium.launch({ args: ['--use-angle=metal', '--enable-gpu', '--ignore-gpu-blocklist'] })
try {
  for (const dir of args) {
    const json = fs.readFileSync(path.join(dir, 'style.json'), 'utf8').replaceAll('local://', `${origin}/integration/`)
    const style = JSON.parse(json)
    const test = { width: 512, height: 512, ...style.metadata?.test }
    const tab = await browser.newPage({ viewport: { width: test.width, height: test.height }, deviceScaleFactor: 1 })
    tab.on('console', m => console.log(m.type(), m.text().slice(0, 300)))
    tab.on('pageerror', e => console.log('pageerror', e.message))
    await tab.route(`${origin}/**`, route => {
      const url = new URL(route.request().url())
      if (url.pathname === '/') return route.fulfill({ body: page(style, test), contentType: 'text/html' })
      if (url.pathname === '/bundle.js' && bundle) return route.fulfill({ body: fs.readFileSync(bundle), contentType: 'text/javascript' })
      if (bundle && /^\/[\w.-]+\.ts$/.test(url.pathname)) {
        const file = worker(url.pathname.slice(1))
        if (file) return route.fulfill({ body: fs.readFileSync(file), contentType: 'text/javascript' })
      }
      const file = url.pathname.startsWith('/maplibre/') ? path.join(dist, url.pathname.slice('/maplibre/'.length))
        : url.pathname.startsWith('/integration/') ? path.join(integration, decodeURIComponent(url.pathname.slice('/integration/'.length)))
          : null
      if (!file || !fs.existsSync(file)) {
        const body = url.pathname.startsWith('/integration/') && cached(decodeURIComponent(url.pathname.slice('/integration/'.length)))
        return body ? route.fulfill({ body, headers: { 'content-type': 'application/x-protobuf', 'access-control-allow-origin': '*' } })
          : route.fulfill({ status: 404, body: '' })
      }
      return route.fulfill({ body: fs.readFileSync(file), headers: { 'content-type': mime[path.extname(file)] ?? 'application/octet-stream', 'access-control-allow-origin': '*' } })
    })
    await tab.goto(`${origin}/`)
    const png = await tab.waitForFunction(() => window.__png, null, { timeout: 180000 })
    const data = (await png.jsonValue()).split(',')[1]
    fs.writeFileSync(path.join(dir, 'expected.png'), Buffer.from(data, 'base64'))
    console.log('wrote', path.join(dir, 'expected.png'))
    await tab.close()
  }
} finally {
  await browser.close()
}
