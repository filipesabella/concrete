import { finish, type Box, type Point, type Scene } from './world.ts'

// Centimetres throughout. Keep the same body, eye level and stride as Walker.cpp.
const radius = 28,
  height = 180,
  maxStep = 30
export const eyes = 168
export const tick = 1 / 120

export function obstacles(scene: Scene): Box[] {
  return [scene.space, ...scene.stairs].flatMap((b) => [
    ...b.solid.filter((s) => s.finish !== finish.water && s.finish !== finish.fallingWater),
    ...b.barriers,
  ])
}

function overlaps(x: number, y: number, { min, max }: Box) {
  const dx = Math.max(0, min[0] - x, x - max[0])
  const dy = Math.max(0, min[1] - y, y - max[1])
  return dx * dx + dy * dy < radius * radius
}

export function walker(scene: Scene) {
  const [x, y, z] = scene.entrance
  return {
    x,
    y,
    z,
    vx: 0,
    vy: 0,
    vz: 0,
    eye: z + eyes,
    yaw: (scene.heading * Math.PI) / 2,
    pitch: 0,
  }
}
export type Walker = ReturnType<typeof walker>
export const body = (p: Walker): Point => [p.x, p.y, p.z + height / 2]

export function look(p: Walker, dx: number, dy: number) {
  const limit = (88 * Math.PI) / 180
  p.yaw += dx * 0.0016
  p.pitch = Math.min(limit, Math.max(-limit, p.pitch - dy * 0.0016))
}

const speeds = { walk: 150, run: 400, super: 2000 }

export function direction(p: Walker, forward: number, right: number, pace: keyof typeof speeds) {
  const scale = speeds[pace] / Math.max(1, Math.hypot(forward, right))
  const s = Math.sin(p.yaw),
    c = Math.cos(p.yaw)
  const dx = scale * (s * forward + c * right) - p.vx
  const dy = scale * (c * forward - s * right) - p.vy
  // At super speed normal braking would take over 30 metres.
  const acceleration =
    pace === 'super' ? 1 : Math.min(1, (600 * tick) / Math.max(1, Math.hypot(dx, dy)))
  p.vx += dx * acceleration
  p.vy += dy * acceleration
}

// Slide along blocked axes, keeping each horizontal step well below a tread.
export function move(p: Walker, scene: Scene, solid: Box[]) {
  function attempt(x: number, y: number) {
    let floor = -Infinity,
      ceiling = Infinity
    for (const b of solid) {
      if (!overlaps(x, y, b)) continue
      if (b.max[2] <= p.z + maxStep) floor = Math.max(floor, b.max[2])
      else ceiling = Math.min(ceiling, b.min[2])
    }
    const z = Math.max(p.z, floor)
    if (ceiling < z + height) return false
    const ball = scene.space.ball
    if (ball) {
      const [cx, cy, cz] = ball.centre
      const dz = Math.max(0, z - cz, cz - (z + height))
      if (Math.hypot(Math.max(0, Math.hypot(x - cx, y - cy) - radius), dz) < ball.radius)
        return false
    }
    p.x = x
    p.y = y
    // Follow downward risers, fall from higher ledges under gravity.
    if (floor >= p.z - maxStep) {
      p.z = floor
      p.vz = 0
    }
    return true
  }
  if (!attempt(p.x + p.vx * tick, p.y)) p.vx = 0
  if (!attempt(p.x, p.y + p.vy * tick)) p.vy = 0
  p.vz -= 981 * tick
  const next = p.z + p.vz * tick
  for (const b of solid) {
    if (b.max[2] <= p.z && b.max[2] >= next && overlaps(p.x, p.y, b)) {
      p.z = b.max[2]
      p.vz = 0
      break
    }
  }
  if (p.vz) p.z = next
  const level = p.z + eyes
  p.eye = level + Math.max(-30, Math.min(30, (p.eye - level) * (1 - 10 * tick)))
}

// The guide steers the same collision body as the player, even on open flights.
export function guide(p: Walker, route: Point[]) {
  while (route.length && Math.hypot(route[0][0] - p.x, route[0][1] - p.y) < 4) route.shift()
  if (!route.length) throw Error('Route ended before the stair crossing')
  const dx = route[0][0] - p.x,
    dy = route[0][1] - p.y
  const turn = Math.atan2(dx, dy) - p.yaw
  p.yaw += Math.atan2(Math.sin(turn), Math.cos(turn)) * 6 * tick
  const speed = speeds.run / Math.hypot(dx, dy)
  p.vx = dx * speed
  p.vy = dy * speed
}
