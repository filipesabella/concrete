import { middle, size } from './materials.ts'
import { eyes, obstacles, walker } from './walker.ts'
import type { Point, Scene } from './world.ts'

// Follow the shot list in Walker.cpp. A feature needs a clear line of sight.
export function views(scene: Scene, path: Point[]) {
  const start = walker(scene)
  const rad = Math.PI / 180
  function at([x, y, z]: Point, yaw: number, pitch: number) {
    // Unreal places the capsule two centimetres above each camera mark.
    return { ...start, x, y, z, eye: z + eyes + 2, yaw, pitch }
  }
  function facing(from: Point, to: Point, offset = 0) {
    const dx = to[0] - from[0],
      dy = to[1] - from[1],
      dz = to[2] - from[2] - offset
    return at(from, Math.atan2(dx, dy), Math.atan2(dz, Math.hypot(dx, dy)))
  }
  const [door, landing, exit] = path.slice(-3)
  const shots = [
    at(scene.entrance, start.yaw, 3 * rad),
    at(scene.entrance, start.yaw + 68 * rad, 8 * rad),
    at(path[Math.floor(path.length / 2)], start.yaw + 140 * rad, 3 * rad),
    facing(door, landing),
    facing(landing, exit),
  ]
  if (scene.feature) {
    const centre = middle(scene.feature)
    const extent = size(scene.feature)
    const reach = Math.hypot(extent.x, extent.y) / 2 + 10
    // Invisible pool barriers stop the walker but leave the view unobstructed.
    const solid = obstacles(scene).filter((b) => 'finish' in b)
    for (let angle = 0; angle < 360; angle += 15) {
      const along = (distance: number): Point => [
        centre.x + distance * Math.sin(angle * rad),
        centre.y + distance * Math.cos(angle * rad),
        start.z,
      ]
      const blocked = (distance: number) => {
        const [x, y] = along(distance)
        return solid.some(
          (b) =>
            x > b.min[0] - 40 &&
            x < b.max[0] + 40 &&
            y > b.min[1] - 40 &&
            y < b.max[1] + 40 &&
            start.eye > b.min[2] - 40 &&
            start.eye < b.max[2] + 40
        )
      }
      let distance = 480
      while (distance > reach && !blocked(distance)) distance -= 10
      if (distance <= reach) {
        shots.push(facing(along(480), centre.toArray(), eyes))
        break
      }
    }
  }
  return shots
}
