import * as T from 'three'
import { vec, type Emitter } from './units.ts'
import { finish, type Box, type Scene } from './world.ts'

// Unreal traces some of its indirect light on the screen. There the rays also
// find the glowing panels and lamps, which add to the light they cast.
const steps = [-0.8, -0.4, 0, 0.4, 0.8]
const grid = steps.flatMap((x) => steps.map((y) => [x, y]))

export function glowing({ space, stairs }: Scene, lights: Emitter[][]) {
  const boxes = [space, ...stairs]
    .flatMap(({ solid }) => solid)
    .filter((b) => b.finish !== finish.water && b.finish !== finish.fallingWater)
    .map((b: Box) => new T.Box3(vec(b.min), vec(b.max)))
  const glows = lights.map(() => ({ value: [0, 0] }))
  const point = new T.Vector3(),
    seen = new T.Vector3(),
    met = new T.Vector3(),
    ray = new T.Ray()
  const inView = ({ centre, u, v, radius }: Emitter, camera: T.Camera) =>
    grid.reduce((sum, [x, y]) => {
      point.copy(centre).addScaledVector(u, x).addScaledVector(v, y)
      seen.copy(point).applyMatrix4(camera.matrixWorldInverse)
      if (seen.z >= 0) return sum
      seen.applyMatrix4(camera.projectionMatrix)
      // Fade towards the edges of the screen, so that turning stays smooth.
      const edge = Math.min(1 - Math.abs(seen.x), 1 - Math.abs(seen.y))
      if (edge <= 0) return sum
      ray.origin.copy(camera.position)
      ray.direction.copy(point).sub(camera.position)
      const far = ray.direction.length() - radius * 2
      ray.direction.normalize()
      const hidden = boxes.some(
        (b) => ray.intersectBox(b, met) && met.distanceTo(ray.origin) < far - 5
      )
      return hidden ? sum : sum + T.MathUtils.smoothstep(edge, 0, 0.15)
    }, 0) / grid.length
  return {
    glows,
    update(camera: T.Camera, dt: number) {
      camera.updateMatrixWorld()
      lights.forEach((own, group) =>
        own.forEach((e, i) => {
          const { value } = glows[group]
          const wanted = e.glow * inView(e, camera)
          value[i] += (wanted - value[i]) * Math.min(1, 6 * dt)
        })
      )
    },
  }
}
