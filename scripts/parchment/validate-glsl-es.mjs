// Compiles every generated OpenGL shader (include/mln/shaders/gl/*.hpp) as OpenGL ES 3.00 with glslangValidator, the
// way ShaderProgramGL assembles it: `#version 300 es`, the program defines, the variant's `HAS_UNIFORM_*` defines,
// the prelude, the source. Each shader is compiled with none of its `HAS_UNIFORM_*` defines, with all of them, and
// with each alone. Needs glslangValidator (`brew install glslang`).
//   node scripts/parchment/validate-glsl-es.mjs
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

const root = path.resolve(path.dirname(new URL(import.meta.url).pathname), '../..')
const gl = path.join(root, 'include/mln/shaders/gl')
const strings = text => Object.fromEntries([...text.matchAll(/static constexpr const char\* (\w+) = R"\(([\s\S]*?)\)";/g)].map(m => [m[1], m[2]]))
const prelude = strings(fs.readFileSync(path.join(gl, 'prelude.hpp'), 'utf8'))
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'glsl-es-'))

let compiled = 0
let failed = 0
for (const file of fs.readdirSync(gl).filter(f => f.endsWith('.hpp') && f !== 'prelude.hpp')) {
  const shader = strings(fs.readFileSync(path.join(gl, file), 'utf8'))
  for (const stage of ['vertex', 'fragment']) {
    const source = shader[stage]
    if (!source) continue
    const defines = [...new Set([...source.matchAll(/HAS_UNIFORM_(\w+)/g)].map(m => m[1]))]
    const variants = [[], ...(defines.length ? [defines] : []), ...(defines.length > 1 ? defines.map(d => [d]) : [])]
    for (const variant of variants) {
      const text = ['#version 300 es', '#define DEVICE_PIXEL_RATIO 1.0', ...variant.map(d => `#define HAS_UNIFORM_${d}`),
        prelude[stage], source].join('\n')
      const out = path.join(tmp, `${file}.${compiled}.${stage === 'vertex' ? 'vert' : 'frag'}`)
      fs.writeFileSync(out, text)
      compiled++
      try {
        execFileSync('glslangValidator', [out], { encoding: 'utf8' })
      } catch (error) {
        failed++
        console.error(`${file} ${stage} [${variant.join(', ') || 'no uniforms'}]\n${error.stdout}`)
      }
    }
  }
}
console.log(`${compiled - failed} of ${compiled} shader variants compile as OpenGL ES 3.00`)
if (failed) process.exit(1)
