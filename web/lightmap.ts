import * as T from 'three'
import { finish, type Scene, type Box, type Block } from './world.ts'
import bake from './lightmap.glsl'

// A room is static until the next crossing. Sample the fixtures and sky once on
// each exposed concrete face, then reuse the result in the main and mirrored views.
const axisPairs = [
  [1, 2],
  [0, 2],
  [0, 1],
]
const width = 512

function faces(blocks: Block[], bounds: Box) {
  return blocks.flatMap((b, id) =>
    Array.from({ length: 6 }, (_, side) => {
      const axis = side >> 1
      const [u, v] = axisPairs[axis]
      const sign = side % 2 ? 1 : -1
      const height = sign > 0 ? b.max[axis] : b.min[axis]
      const origin = [...b.min]
      origin[axis] = height + sign * 0.5
      const visible =
        origin.every((x, k) => x <= bounds.max[k] + 100 && b.max[k] >= bounds.min[k] - 100) &&
        height >= bounds.min[axis] - 100 &&
        b.max[u] - b.min[u] < 20000 &&
        b.max[v] - b.min[v] < 20000
      return {
        id,
        side,
        u,
        v,
        origin,
        sign,
        axis,
        du: b.max[u] - b.min[u],
        dv: b.max[v] - b.min[v],
        visible,
      }
    }).filter((f) => f.visible)
  )
}

export function bakeLight(
  gl: T.WebGLRenderer,
  world: Scene,
  lights: (T.RectAreaLight | T.PointLight)[],
  { shadedSkylight, shadedWindow }: { shadedSkylight: boolean; shadedWindow: boolean }
) {
  const { space, bounds } = world
  const concrete = space.solid.filter((b) => b.finish === finish.concrete)
  const surfaces = faces(concrete, bounds)
  const area = surfaces.reduce((a, f) => a + f.du * f.dv, 0)
  // Bound ray work in crowded rooms as intersection cost grows with the box count.
  const budget = 160000 * Math.min(1, 90 / concrete.length)
  const spacing = Math.max(9, Math.sqrt(area / budget))
  // Floor slabs and columns meet on a 45 cm grid. Put equal numbers of
  // samples in each cell so a column edge falls between two texel centres.
  const floor = surfaces.filter(
    (f) => shadedSkylight && f.side === 5 && f.origin[2] === space.floor + 0.5
  )
  const floorArea = floor.reduce((a, f) => a + f.du * f.dv, 0)
  // Cap the extra floor work in large halls and keep each slab on one row.
  const floorStep = [15, 22.5, 45].find(
    (step) =>
      step < spacing &&
      floorArea / (step * step) <= budget * 0.6 &&
      floor.every((f) => f.du / step + 2 <= width)
  )
  const rows = surfaces
    .map((f) => {
      const aligned = floorStep !== undefined && floor.includes(f)
      const step = aligned ? floorStep : spacing
      const padding = aligned ? 1 : 0.5
      return {
        ...f,
        padding,
        w: Math.min(width, Math.ceil(f.du / step) + 2 * padding),
        h: Math.ceil(f.dv / step) + 2 * padding,
      }
    })
    .sort((a, b) => b.h - a.h)
  const corners: number[] = [],
    points: number[] = [],
    limits: number[] = [],
    normals: number[] = []
  // The six columns correspond to -X, +X, -Y, +Y, -Z, +Z.
  const table = new Float32Array(concrete.length * 6 * 4)
  let x = 0,
    y = 0,
    end = 0
  for (const { id, side, u, v, origin, axis, sign, du, dv, w, h, padding } of rows) {
    if (x + w > width) {
      x = 0
      y = end
    }
    const spanU = w - 2 * padding,
      spanV = h - 2 * padding
    table.set([x + padding, y + padding, spanU, spanV], (id * 6 + side) * 4)
    for (const idx of [0, 1, 2, 2, 1, 3]) {
      const i = idx % 2,
        j = idx >> 1
      corners.push(x + i * w, y + j * h, 0)
      limits.push(x + 0.5, y + 0.5, x + w - 0.5, y + h - 0.5)
      const point = [...origin],
        normal = [0, 0, 0]
      // Regular faces sample just inside their edges. Aligned floors
      // have a guard texel outside each edge for bilinear filtering.
      const inset = padding === 1 ? 0 : 0.5
      point[u] += inset + ((du - 2 * inset) * (i * w - padding)) / spanU
      point[v] += inset + ((dv - 2 * inset) * (j * h - padding)) / spanV
      normal[axis] = sign
      points.push(...point)
      normals.push(...normal)
    }
    end = Math.max(end, y + h)
    x += w
  }
  // Reserve a strip for the sphere's longitude and latitude.
  const sphereRect = new T.Vector4(0.5, end + 0.5, 128, 64)
  if (space.ball) {
    for (const idx of [0, 1, 2, 2, 1, 3]) {
      const col = (idx % 2) * 129,
        row = (idx >> 1) * 65
      corners.push(col, end + row, 0)
      limits.push(0.5, end + 0.5, 128.5, end + 64.5)
      points.push((col - 0.5) / 128, (row - 0.5) / 64, 0)
      normals.push(0, 0, 0)
    }
    end += 65
  }
  const roomMin = new T.Vector3(...bounds.min)
  const roomMax = new T.Vector3(...bounds.max)
  // Measure from the room side of the opening. The wall is split between
  // two meshes, but light should fall off from the same plane on both.
  const doorways = world.doorways.map(({ min, max }, i) => {
    const centre = new T.Vector3(...min).lerp(new T.Vector3(...max), 0.5)
    const origin = centre.clone().clamp(roomMin, roomMax)
    const outward = centre.sub(origin).normalize()
    // A single texel per indoor opening looks back into the room. Outdoors
    // the hemisphere light already supplies the diffuse sky at the door.
    if (lights.length) {
      const sample = origin.clone().addScaledVector(outward, -0.5)
      for (const idx of [0, 1, 2, 2, 1, 3]) {
        corners.push(i + (idx % 2), end + (idx >> 1), 0)
        limits.push(i + 0.5, end + 0.5, i + 0.5, end + 0.5)
        points.push(sample.x, sample.y, sample.z)
        normals.push(-outward.x, -outward.y, 0)
      }
    }
    const span = outward.x ? max[1] - min[1] : max[0] - min[0]
    return {
      origin: origin.setZ(min[2]),
      outward: new T.Vector2(outward.x, outward.y),
      size: new T.Vector2(span, max[2] - min[2]),
    }
  })
  if (lights.length) end++
  const lookup = new T.DataTexture(table, 6, concrete.length, T.RGBAFormat, T.FloatType)
  lookup.needsUpdate = true
  const map = new T.WebGLRenderTarget(width, end, { depthBuffer: false })
  const geometry = new T.BufferGeometry()
  geometry.setAttribute('position', new T.Float32BufferAttribute(corners, 3))
  geometry.setAttribute('point', new T.Float32BufferAttribute(points, 3))
  geometry.setAttribute('limits', new T.Float32BufferAttribute(limits, 4))
  geometry.setAttribute('normal', new T.Float32BufferAttribute(normals, 3))

  // Boundary walls only need testing for light arriving from outside a recess.
  const obstacles = space.solid.filter(
    (b) =>
      b.finish !== finish.water &&
      b.finish !== finish.fallingWater &&
      b.max.every((a, k) => a >= bounds.min[k]) &&
      b.min.every((a, k) => a <= bounds.max[k])
  )
  const extents = new Float32Array(obstacles.length * 8)
  obstacles.forEach((b, i) => {
    extents.set(b.min, i * 8)
    extents[i * 8 + 3] = concrete.indexOf(b)
    extents.set(b.max, i * 8 + 4)
  })
  const boxes = new T.DataTexture(extents, 2, obstacles.length, T.RGBAFormat, T.FloatType)
  boxes.needsUpdate = true
  const axes = (basis: T.Vector3) =>
    lights.map((p) =>
      p instanceof T.RectAreaLight
        ? basis
            .clone()
            .applyQuaternion(p.quaternion)
            .multiplyScalar(basis.x ? p.width : p.height)
        : new T.Vector3()
    )
  // Leave headroom for the bright spill around a window in the 8-bit atlas.
  const bounceRange = { value: shadedWindow ? 3 : 1 }
  const material = new T.ShaderMaterial({
    uniforms: {
      directMap: { value: null as T.Texture | null },
      bounce: { value: false },
      shadedSkylight: { value: shadedSkylight },
      shadedWindow: { value: shadedWindow },
      bounceRange,
      faceTable: { value: lookup },
      roomMin: { value: roomMin },
      roomMax: { value: roomMax },
      radiance: { value: lights.map((p) => p.intensity) },
      boxes: { value: boxes },
      extent: { value: new T.Vector2(width, end) },
      ball: {
        value: space.ball
          ? new T.Vector4(...space.ball.centre, space.ball.radius)
          : new T.Vector4(),
      },
      centres: { value: lights.map((p) => p.position) },
      horizontal: { value: axes(new T.Vector3(1, 0, 0)) },
      vertical: { value: axes(new T.Vector3(0, 1, 0)) },
    },
    defines: { EMITTERS: lights.length },
    vertexShader: `
      attribute vec3 point;
      attribute vec4 limits;
      uniform vec2 extent;
      varying vec3 pointOnFace, axisNormal;
      varying vec4 faceLimits;
      void main() {
        pointOnFace=point; axisNormal=normal;
        faceLimits=limits;
        gl_Position=vec4(position.xy*2./extent-1.,0.,1.);
      }
    `,
    fragmentShader: bake,
  })
  const mesh = new T.Mesh(geometry, material)
  mesh.frustumCulled = false
  const previous = gl.getRenderTarget()
  const camera = new T.OrthographicCamera()
  // Resolve direct irradiance before tracing the first diffuse bounce.
  const direct = lights.length ? map.clone() : undefined
  if (direct) {
    gl.setRenderTarget(direct)
    gl.render(mesh, camera)
    material.uniforms.bounce.value = true
    material.uniforms.directMap.value = direct.texture
  }
  gl.setRenderTarget(map)
  gl.render(mesh, camera)
  direct?.dispose()
  gl.setRenderTarget(previous)
  geometry.dispose()
  material.dispose()
  boxes.dispose()
  return {
    map,
    lookup,
    doorways,
    shadedWindow,
    sphereRect,
    bounceRange,
    dispose() {
      map.dispose()
      lookup.dispose()
    },
  }
}

export type Lightmap = ReturnType<typeof bakeLight>
