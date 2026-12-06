// Camera operations of the render tests, for render-web-reference.mjs --bundle.
export function operation(map: any, op: unknown[]): boolean {
  if (op[0] === 'setVerticalFieldOfView') {
    map.setVerticalFieldOfView(op[1])
    return true
  }
  return false
}
