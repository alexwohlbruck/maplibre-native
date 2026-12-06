// OpenGL ES refuses to link a program whose vertex and fragment shaders declare a
// shared uniform block with different members; Metal never checks, so iOS can't catch it.
import fs from 'node:fs'
import path from 'node:path'

const dir = path.join(path.dirname(new URL(import.meta.url).pathname), '../../shaders')
const blocks = src => {
  const out = new Map()
  for (const m of src.matchAll(/layout\s*\(\s*std140\s*\)\s*uniform\s+(\w+)\s*\{([^}]*)\}/g)) {
    out.set(m[1], m[2].split(';').map(s => s.replace(/\/\/.*$/gm, '').trim().replace(/\s+/g, ' ')).filter(Boolean))
  }
  return out
}

const read = file => fs.readFileSync(path.join(dir, file), 'utf8').replace(/^#include "([\w.]+)".*$/gm, (m, f) => read(f))

let failures = 0
for (const file of fs.readdirSync(dir).filter(f => f.endsWith('.vertex.glsl'))) {
  const fragFile = file.replace('.vertex.glsl', '.fragment.glsl')
  if (!fs.existsSync(path.join(dir, fragFile))) continue
  const vert = blocks(read(file))
  const frag = blocks(read(fragFile))
  for (const [name, members] of vert) {
    const other = frag.get(name)
    if (other && other.join(';') !== members.join(';')) {
      failures++
      console.error(`${file} / ${fragFile}: uniform block ${name} differs\n  vertex:   ${members.join('; ')}\n  fragment: ${other.join('; ')}`)
    }
  }
}
if (failures) process.exit(1)
console.log('Every shared uniform block matches between vertex and fragment shaders')
