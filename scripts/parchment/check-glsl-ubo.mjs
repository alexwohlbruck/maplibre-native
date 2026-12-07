// OpenGL ES refuses a program that Metal and desktop GL accept, so these only show on Android:
// - a uniform block shared by the vertex and fragment shaders with different members (the link fails);
// - a block member named like a member of another block, or like a plain uniform or sampler, in one stage: GLSL ES puts
//   block members in the stage's global scope, so the shader does not compile ("redefinition of an interface block
//   member name");
// - the same across the program's two stages, blocks without instance names included: the link fails ("Ambiguous
//   field ... in blocks ... which don't have instance names").
//   node scripts/parchment/check-glsl-ubo.mjs [--self-test]
import fs from 'node:fs'
import path from 'node:path'

const dir = path.join(path.dirname(new URL(import.meta.url).pathname), '../../shaders')
const stripComments = src => src.replace(/\/\*[\s\S]*?\*\//g, '').replace(/\/\/.*$/gm, '')

const blocks = src => {
  const out = new Map()
  for (const m of stripComments(src).matchAll(/layout\s*\(\s*std140\s*\)\s*uniform\s+(\w+)\s*\{([^}]*)\}/g)) {
    out.set(m[1], m[2].split(';').map(s => s.trim().replace(/\s+/g, ' ')).filter(Boolean))
  }
  return out
}

/** The name a declaration such as `highp vec4 u_colors[16]` declares. */
const declared = member => member.replace(/\[[^\]]*\]\s*$/, '').trim().split(' ').pop()

/** Name clashes within one stage: block members against each other, and against plain uniforms and samplers. */
export function clashes(src) {
  const code = stripComments(src)
  const owners = new Map()
  const errors = []
  for (const [block, members] of blocks(code)) {
    for (const member of members) {
      const name = declared(member)
      if (owners.has(name)) errors.push(`${name}: a member of ${block} and of ${owners.get(name)}`)
      else owners.set(name, block)
    }
  }
  const outside = code.replace(/layout\s*\(\s*std140\s*\)\s*uniform\s+\w+\s*\{[^}]*\}\s*\w*\s*;/g, '')
  for (const m of outside.matchAll(/(?:^|;|\n)\s*uniform\s+(?:(?:lowp|mediump|highp)\s+)?\w+\s+(\w+)\s*(?:\[[^\]]*\])?\s*;/g)) {
    if (owners.has(m[1])) errors.push(`${m[1]}: a member of ${owners.get(m[1])} and a plain uniform`)
  }
  return errors
}

/** Uniform names a stage declares: each block member with its block, each plain uniform or sampler with null. */
function names(src) {
  const code = stripComments(src)
  const out = []
  for (const [block, members] of blocks(code)) for (const member of members) out.push([declared(member), block])
  const outside = code.replace(/layout\s*\(\s*std140\s*\)\s*uniform\s+\w+\s*\{[^}]*\}\s*\w*\s*;/g, '')
  for (const m of outside.matchAll(/(?:^|;|\n)\s*uniform\s+(?:(?:lowp|mediump|highp)\s+)?\w+\s+(\w+)\s*(?:\[[^\]]*\])?\s*;/g)) out.push([m[1], null])
  return out
}

/** Name clashes between the vertex and the fragment stage of one program; a block both stages declare is one block. */
export function programClashes(vertex, fragment) {
  const errors = []
  const fragmentNames = new Map(names(fragment))
  for (const [name, block] of names(vertex)) {
    if (!fragmentNames.has(name)) continue
    const other = fragmentNames.get(name)
    if (block === other) continue
    const owner = b => (b ? `a member of ${b}` : 'a plain uniform')
    if (block || other) errors.push(`${name}: ${owner(block)} in the vertex shader and ${owner(other)} in the fragment shader`)
  }
  return errors
}

function selfTest() {
  const cases = [
    ['layout (std140) uniform A { highp vec4 u_light; };\nlayout (std140) uniform B { highp vec4 u_light; };', 1],
    ['layout (std140) uniform A { highp vec4 u_occlusion; };\nuniform sampler2D u_occlusion;', 1],
    ['layout (std140) uniform A { highp vec4 u_colors[16]; };\nuniform highp sampler2DShadow u_colors;', 1],
    ['layout (std140) uniform A { highp vec4 u_a; };\n// uniform sampler2D u_a;\nuniform sampler2D u_b;', 0],
    ['layout (std140) uniform A { highp mat4 u_matrix; };\nlayout (std140) uniform B { highp mat4 u_matrix_sun; };', 0],
  ]
  const programCases = [
    ['layout (std140) uniform DeckPropsUBO { highp vec4 u_light; };', 'layout (std140) uniform ShadingUBO { highp vec4 u_light; };', 1],
    ['layout (std140) uniform A { highp vec4 u_light; };', 'uniform sampler2D u_light;', 1],
    ['layout (std140) uniform A { highp vec4 u_light; };', 'layout (std140) uniform A { highp vec4 u_light; };', 0],
    ['uniform sampler2D u_image;', 'uniform sampler2D u_image;', 0],
    ['layout (std140) uniform A { highp vec4 u_deck_light; };', 'layout (std140) uniform B { highp vec4 u_light; };', 0],
  ]
  let failed = 0
  const check = (found, expected, src) => {
    if (found === expected) return
    failed++
    console.error(`self-test: expected ${expected} clash(es), found ${found} in:\n${src}`)
  }
  for (const [src, expected] of cases) check(clashes(src).length, expected, src)
  for (const [vertex, fragment, expected] of programCases) check(programClashes(vertex, fragment).length, expected, `${vertex}\n--\n${fragment}`)
  if (failed) process.exit(1)
  console.log(`check-glsl-ubo self-test: ${cases.length + programCases.length} cases pass`)
}

if (process.argv.includes('--self-test')) {
  selfTest()
  process.exit(0)
}

const read = file => fs.readFileSync(path.join(dir, file), 'utf8').replace(/^#include "([\w.]+)".*$/gm, (m, f) => read(f))

let failures = 0
for (const file of fs.readdirSync(dir).filter(f => f.endsWith('.glsl') && !f.startsWith('_'))) {
  for (const error of clashes(read(file))) {
    failures++
    console.error(`${file}: ${error}`)
  }
}
for (const file of fs.readdirSync(dir).filter(f => f.endsWith('.vertex.glsl') && !f.startsWith('_'))) {
  const fragFile = file.replace('.vertex.glsl', '.fragment.glsl')
  if (!fs.existsSync(path.join(dir, fragFile))) continue
  // Linked as the runtime links it, each stage after its prelude.
  const vertexSource = read('_prelude.vertex.glsl') + read(file)
  const fragmentSource = read('_prelude.fragment.glsl') + read(fragFile)
  for (const error of programClashes(vertexSource, fragmentSource)) {
    failures++
    console.error(`${file} / ${fragFile}: ${error}`)
  }
  const vert = blocks(vertexSource)
  const frag = blocks(fragmentSource)
  for (const [name, members] of vert) {
    const other = frag.get(name)
    if (other && other.join(';') !== members.join(';')) {
      failures++
      console.error(`${file} / ${fragFile}: uniform block ${name} differs\n  vertex:   ${members.join('; ')}\n  fragment: ${other.join('; ')}`)
    }
  }
}
if (failures) process.exit(1)
console.log('Every shared uniform block matches between vertex and fragment shaders, and no stage or program reuses a name')
