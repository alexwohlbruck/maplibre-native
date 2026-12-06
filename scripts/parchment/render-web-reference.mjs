#!/usr/bin/env node
// Renders render tests with the web fork, in headless Chromium, and writes each test's expected.png.
//
//   node scripts/parchment/render-web-reference.mjs metrics/integration/render-tests/<group>/<test> [...]
//
// The web fork is the copy Parchment's web app installs (`PARCHMENT_WEB`, default ../parchment/web), with its
// Playwright. `local://` URLs are served from the flat fixtures in metrics/integration. Supports the test metadata
// `width`, `height`, `pixelRatio` and `centerClampedToGround`; operations are not run.
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const web = path.resolve(process.env.PARCHMENT_WEB ?? path.join(root, '../parchment/web'))
const dist = path.join(web, 'node_modules/maplibre-gl/dist')
const { chromium } = await import(path.join(web, 'node_modules/playwright/index.mjs'))
const integration = path.join(root, 'metrics/integration')
const origin = 'http://ref.local'

const mime = { '.mjs': 'text/javascript', '.js': 'text/javascript', '.json': 'application/json', '.png': 'image/png',
  '.pbf': 'application/x-protobuf', '.mvt': 'application/x-protobuf', '.webp': 'image/webp' }

const page = (style, test) => `<!doctype html><html><head><style>html,body{margin:0}</style></head><body>
<div id=map style="width:${test.width}px;height:${test.height}px"></div>
<script type=module>
import * as maplibregl from '/maplibre/maplibre-gl.mjs'
const map = new maplibregl.Map({ container: 'map', style: ${JSON.stringify(style)}, interactive: false,
  attributionControl: false, fadeDuration: 0, pixelRatio: ${test.pixelRatio ?? 1}, canvasContextAttributes: { preserveDrawingBuffer: true },
  centerClampedToGround: ${test.centerClampedToGround ?? true} })
map.on('error', e => console.log('maperror', e.error?.message))
map.once('idle', () => requestAnimationFrame(() => requestAnimationFrame(() => {
  window.__png = map.getCanvas().toDataURL('image/png')
})))
</script></body></html>`

const browser = await chromium.launch({ args: ['--use-angle=metal', '--enable-gpu', '--ignore-gpu-blocklist'] })
try {
  for (const dir of process.argv.slice(2)) {
    const json = fs.readFileSync(path.join(dir, 'style.json'), 'utf8').replaceAll('local://', `${origin}/integration/`)
    const style = JSON.parse(json)
    const test = { width: 512, height: 512, ...style.metadata?.test }
    const tab = await browser.newPage({ viewport: { width: test.width, height: test.height }, deviceScaleFactor: 1 })
    tab.on('console', m => console.log(m.type(), m.text().slice(0, 300)))
    tab.on('pageerror', e => console.log('pageerror', e.message))
    await tab.route(`${origin}/**`, route => {
      const url = new URL(route.request().url())
      if (url.pathname === '/') return route.fulfill({ body: page(style, test), contentType: 'text/html' })
      const file = url.pathname.startsWith('/maplibre/') ? path.join(dist, url.pathname.slice('/maplibre/'.length))
        : url.pathname.startsWith('/integration/') ? path.join(integration, decodeURIComponent(url.pathname.slice('/integration/'.length)))
          : null
      if (!file || !fs.existsSync(file)) return route.fulfill({ status: 404, body: '' })
      return route.fulfill({ body: fs.readFileSync(file), headers: { 'content-type': mime[path.extname(file)] ?? 'application/octet-stream', 'access-control-allow-origin': '*' } })
    })
    await tab.goto(`${origin}/`)
    const png = await tab.waitForFunction(() => window.__png, null, { timeout: 60000 })
    const data = (await png.jsonValue()).split(',')[1]
    fs.writeFileSync(path.join(dir, 'expected.png'), Buffer.from(data, 'base64'))
    console.log('wrote', path.join(dir, 'expected.png'))
    await tab.close()
  }
} finally {
  await browser.close()
}
