import * as T from 'three'
import postprocess from './post.glsl'
import noise from './noise.glsl'
import { Reflector } from 'three/addons/objects/Reflector.js'
import { eyes, pass, run } from './eyes.ts'
import { casting, plain, type Lit, type Scans } from './materials.ts'
import { atmosphere, glowColor, middle, sceneScale, size, vec } from './units.ts'
import { movingWater, openAir, pools, sphere, type Clock } from './weather.ts'
import { baker } from './lightmap.ts'
import { glowing } from './glow.ts'
import { finish, type Block, type Blocks, type Box, type Scene } from './world.ts'
import type { Walker } from './walker.ts'

function boxes(
  scene: T.Scene,
  blocks: Block[],
  rows: number[],
  material: T.Material
) {
  const geometry = new T.BoxGeometry()
  geometry.setAttribute(
    'edgeStyle',
    new T.InstancedBufferAttribute(new Float32Array(blocks.map((b) => b.chamfer)), 1)
  )
  geometry.setAttribute('row', new T.InstancedBufferAttribute(Float32Array.from(rows), 1))
  const mesh = new T.InstancedMesh(geometry, material, blocks.length)
  blocks.forEach((b, i) => {
    const extent = size(b).max(new T.Vector3(0.2, 0.2, 0.2))
    mesh.setMatrixAt(
      i,
      new T.Matrix4().makeScale(extent.x, extent.y, extent.z).setPosition(middle(b))
    )
  })
  mesh.castShadow = mesh.receiveShadow = true
  scene.add(mesh)
  return mesh
}

function raise(
  scene: T.Scene,
  blocks: Blocks,
  group: number,
  scans: Scans,
  seconds: Clock,
  lit: Lit
) {
  const kind = (f: number) => blocks.solid.filter((b) => b.finish === f)
  const rowsOf = (parts: Block[]) => parts.map((b) => lit.light.rows.get(b)!)
  const ocean = kind(finish.water).filter((b) => b.max[2] <= blocks.floor - 300)
  const seaLevel = ocean.length ? Math.max(...ocean.map((b) => b.max[2])) : undefined
  const rain = blocks.sky?.rain
  const structure = kind(finish.concrete)
  const concrete = structure.map((b) => {
    if (!rain || !vec(b.min).equals(vec(rain.shelter.min)) || !vec(b.max).equals(vec(rain.shelter.max)))
      return b
    // Let the slab overlap its supporting walls by half a centimetre.
    // Flush triangle edges can otherwise show pinholes of sky at a distance.
    const min = vec(b.min)
    const max = vec(b.max)
    if (min.x === rain.min[0]) min.x -= 0.5
    if (min.y === rain.min[1]) min.y -= 0.5
    if (max.x === rain.max[0]) max.x += 0.5
    if (max.y === rain.max[1]) max.y += 0.5
    return { ...b, min: min.toArray(), max: max.toArray() }
  })
  boxes(scene, concrete, rowsOf(structure), casting(scans, blocks, false, group, seconds, lit))
  const pieces = kind(finish.furniture)
  if (pieces.length)
    boxes(scene, pieces, rowsOf(pieces), casting(scans, blocks, true, group, seconds, lit))
  for (const [f, grey] of [
    [finish.object, 0.12],
    [finish.canvas, 0.015],
  ]) {
    const parts = kind(f)
    if (parts.length) boxes(scene, parts, rowsOf(parts), plain(grey, blocks, group, lit))
  }
  for (const g of blocks.glows) {
    const color = new T.Color(...glowColor(g, lit.scale).toArray())
    const panel = new T.Mesh(new T.BoxGeometry(), new T.MeshBasicMaterial({ color }))
    panel.position.copy(middle(g))
    panel.scale.copy(size(g))
    scene.add(panel)
  }
  for (const [parts, sea] of [
    [ocean, true],
    [kind(finish.fallingWater), false],
  ] as const) {
    if (!parts.length) continue
    // The distant monoliths rise from the seabed at least as high as the
    // room floor. Exclude the smaller supports below the stairs.
    const towers =
      sea && blocks.sky?.rain && seaLevel !== undefined
        ? concrete.filter((b) => b.min[2] < seaLevel && b.max[2] >= blocks.floor)
        : []
    const material = movingWater(seconds, sea, lit, towers)
    for (const part of parts) {
      const mesh = new T.Mesh(new T.BoxGeometry(), material)
      mesh.position.copy(middle(part))
      mesh.scale.copy(size(part))
      scene.add(mesh)
    }
  }
  if (blocks.ball) return sphere(scene, blocks.ball, scans, seconds, lit, blocks.sky)
}

// Platforms and steps, which only have worn edges on top.
const topChamfer = 1

// The height of the largest platform in the room, if there is one.
function deckLevel({ solid, floor }: Blocks, { min, max }: Box) {
  const area = (b: Block) => size(b).x * size(b).y
  const inside = (b: Block) =>
    [0, 1].every((i) => b.min[i] >= min[i] - 1 && b.max[i] <= max[i] + 1)
  return solid
    .filter((b) => b.finish === finish.concrete && b.chamfer === topChamfer)
    .filter((b) => inside(b) && b.max[2] > floor + 20)
    .sort((a, b) => area(b) - area(a))[0]?.max[2]
}

function dispose(scene: T.Scene) {
  scene.traverse((object) => {
    if (object instanceof T.Mesh || object instanceof T.LineSegments) {
      object.geometry.dispose()
      if (object instanceof Reflector || object instanceof T.InstancedMesh) object.dispose()
      if (!(object instanceof Reflector)) object.material.dispose()
    }
    if (object instanceof T.Light) object.dispose()
  })
}

// The bias of the automatic exposure, in stops. Stairs are darker, "almost
// like twilight".
const roomExposure = -0.85

export function renderer(canvas: HTMLCanvasElement, scans: Scans) {
  const gl = new T.WebGLRenderer({ canvas })
  const camera = new T.PerspectiveCamera(65, 1, 5, 220000)
  // Reflected cameras stay on layer 0 so mirrors never render each other.
  camera.layers.enable(1)
  gl.shadowMap.enabled = true
  gl.shadowMap.type = T.PCFSoftShadowMap
  gl.shadowMap.autoUpdate = false
  let scene = new T.Scene()
  let lit: (Lit & { update: ReturnType<typeof glowing>['update'] }) | undefined
  const seconds = { value: 0 }
  let drops: (() => void) | undefined
  let dusk = 0

  const deep = ['EXT_color_buffer_float', 'EXT_color_buffer_half_float'].some((name) => gl.extensions.has(name))
  const type = deep ? T.HalfFloatType : T.UnsignedByteType
  const target = new T.WebGLRenderTarget(1, 1, {
    type,
    samples: matchMedia('(pointer:coarse)').matches ? 0 : 4,
    depthTexture: new T.DepthTexture(1, 1),
  })
  const image = new T.WebGLRenderTarget(1, 1, {
    type,
    depthBuffer: false,
    generateMipmaps: true,
    minFilter: T.LinearMipmapLinearFilter,
  })
  const puddles = pass(noise + postprocess, {
    pixels: { value: target.texture },
    reflection: { value: null },
    terrace: { value: null },
    terraceLevel: { value: 0 },
    raining: { value: false },
    shelter: { value: new T.Vector4() },
    seconds,
    reflectionMatrix: { value: new T.Matrix4() },
    terraceMatrix: { value: new T.Matrix4() },
    cameraWorld: { value: camera.matrixWorld },
    level: { value: 0 },
    poolLevel: { value: 0 },
    depths: { value: target.depthTexture },
    inverseProjection: { value: camera.projectionMatrixInverse },
  })
  const bakeLight = baker(gl, type)
  const show = eyes(gl, image.texture, type)
  function resize() {
    const width = canvas.clientWidth,
      height = canvas.clientHeight
    camera.aspect = width / height
    camera.fov = T.MathUtils.clamp((360 / Math.PI) * Math.atan(1 / camera.aspect), 55, 85)
    camera.updateProjectionMatrix()
    gl.setPixelRatio(Math.min(window.devicePixelRatio, Math.sqrt(2304000 / (width * height))))
    gl.setSize(width, height, false)
    target.setSize(canvas.width, canvas.height)
    image.setSize(canvas.width, canvas.height)
  }
  resize()
  window.addEventListener('resize', resize)
  return {
    load(world: Scene) {
      dispose(scene)
      lit?.light.dispose()
      scene = new T.Scene()
      const { space, bounds } = world
      const scale = sceneScale(world)
      const air = atmosphere(world, scale)
      const light = bakeLight(world, scale, air)
      const deck = space.sky && deckLevel(space, bounds)
      const here = { light, atmosphere: air, scale, deck, ...glowing(world, light.lights) }
      lit = here
      if (space.sky) openAir(scene, space.sky, space.solid, bounds, seconds, here)
      drops = raise(scene, space, 0, scans, seconds, here)
      world.stairs.forEach((stair, i) => raise(scene, stair, i + 1, scans, seconds, here))
      // Share a single mirrored view between the pools and the floor 12 cm above.
      const water = space.solid.filter(
        (b) => b.finish === finish.water && b.max[2] > space.floor - 300
      )
      const mirror = pools(water, space.floor, seconds, here, space.sky?.rain, space.ball)
      const matrixOf = (m: Reflector) => (m.material as T.ShaderMaterial).uniforms.textureMatrix.value
      const uniforms = puddles.material.uniforms
      uniforms.reflection.value = mirror.getRenderTarget().texture
      uniforms.reflectionMatrix.value = matrixOf(mirror)
      uniforms.level.value = space.floor
      uniforms.poolLevel.value = mirror.position.z
      mirror.layers.set(1)
      scene.add(mirror)
      const rain = space.sky?.rain
      uniforms.raining.value = !!rain
      uniforms.terraceLevel.value = space.floor
      uniforms.terrace.value = null
      if (rain) {
        const { min, max } = rain.shelter
        uniforms.shelter.value.set(min[0], min[1], max[0], max[1])
      }
      // Puddles on a raised deck need a mirror at the deck's own height.
      if (deck !== undefined) {
        const terrace = pools([], deck, seconds, here)
        terrace.layers.set(1)
        uniforms.terrace.value = terrace.getRenderTarget().texture
        uniforms.terraceMatrix.value = matrixOf(terrace)
        uniforms.terraceLevel.value = deck
        scene.add(terrace)
      }
      if (type === T.UnsignedByteType) {
        for (const mesh of scene.children) {
          if (mesh instanceof Reflector) mesh.getRenderTarget().texture.type = T.UnsignedByteType
        }
      }
      gl.shadowMap.needsUpdate = true
    },
    draw(p: Walker, time: number, dt: number, depth: number) {
      seconds.value = time
      drops?.()
      camera.position.set(p.x, p.y, p.eye)
      camera.rotation.set(Math.PI / 2 + p.pitch, 0, -p.yaw, 'ZXY')
      dusk += (T.MathUtils.smoothstep(depth, 0, 250) - dusk) * Math.min(1, 2 * dt)
      lit?.update(camera, dt)
      gl.setRenderTarget(target)
      gl.render(scene, camera)
      run(gl, puddles, image)
      show(lit?.scale ?? 1, roomExposure - dusk, 1 / camera.aspect, dt)
    },
  }
}
