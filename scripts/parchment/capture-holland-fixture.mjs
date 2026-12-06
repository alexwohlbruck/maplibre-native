#!/usr/bin/env node
// Captures the tunnels/holland-z17 render test's production data into metrics/integration/tiles/holland:
//
//   cuts/14-x-y.mvt     Barrelman's `tunnel_cuts` tiles over the Holland Tunnel's Jersey City portals
//   dem/z-x-y.png       Mapterhorn's terrarium DEM tiles under them (512 px webp, stored as png)
//
// and puts them in metrics/cache-style.db too, where the render test runner reads `local://` tiles. The tiles are the
// ones the runner asks for at the test's camera; a tile listed that the server lacks is left out, which both engines
// read as empty.
//
//   node scripts/parchment/capture-holland-fixture.mjs
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { fileURLToPath } from 'node:url'

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..')
const out = path.join(root, 'metrics/integration/tiles/holland')
// Barrelman answers a script's default user agent with 403
const userAgent = 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko)'

const cuts = [[14, 4822, 6158], [14, 4822, 6159], [14, 4823, 6158], [14, 4823, 6159]]
const dem = [
  [12, 1205, 1539],
  [13, 2411, 3079],
  [14, 4822, 6158], [14, 4822, 6159], [14, 4823, 6158], [14, 4823, 6159],
  [15, 9644, 12317], [15, 9644, 12318], [15, 9645, 12317], [15, 9645, 12318], [15, 9646, 12317], [15, 9646, 12318],
]

async function fetchTile(url) {
  const response = await fetch(url, { headers: { 'user-agent': userAgent } })
  if (response.status === 404 || response.status === 204) return null
  if (!response.ok) throw new Error(`${url}: ${response.status}`)
  return Buffer.from(await response.arrayBuffer())
}

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), 'holland-'))
const written = []
for (const [kind, list, url, extension] of [
  ['cuts', cuts, ([z, x, y]) => `https://api.parchment.app/proxy/barrelman/tunnel_cuts/${z}/${x}/${y}?v=1`, 'mvt'],
  ['dem', dem, ([z, x, y]) => `https://tiles.mapterhorn.com/${z}/${x}/${y}.webp`, 'png'],
]) {
  fs.mkdirSync(path.join(out, kind), { recursive: true })
  for (const tile of list) {
    const data = await fetchTile(url(tile))
    if (!data) continue
    const file = path.join(out, kind, `${tile.join('-')}.${extension}`)
    if (extension === 'png') {
      const webp = path.join(scratch, 'tile.webp')
      fs.writeFileSync(webp, data)
      execFileSync('sips', ['-s', 'format', 'png', webp, '--out', file], { stdio: 'ignore' })
    } else {
      fs.writeFileSync(file, data)
    }
    written.push([`http://tiles/holland/${kind}/{z}-{x}-{y}.${extension}`, tile, file])
  }
}

const rows = written.map(([template, [z, x, y], file]) =>
  `insert or replace into tiles (url_template, pixel_ratio, z, x, y, data, compressed, accessed) values ('${template}', 1, ${z}, ${x}, ${y}, x'${fs.readFileSync(file).toString('hex')}', 0, 1768091742);`)
execFileSync('sqlite3', [path.join(root, 'metrics/cache-style.db')], { input: `begin;\n${rows.join('\n')}\ncommit;\n` })
console.log(`wrote ${written.length} tiles`)
