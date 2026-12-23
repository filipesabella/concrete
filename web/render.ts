import * as T from 'three'
import postprocess from './post.glsl'
import { RectAreaLightUniformsLib } from 'three/addons/lights/RectAreaLightUniformsLib.js'
import { Reflector } from 'three/addons/objects/Reflector.js'
import { casting, middle, size, temperature, vec, type Scans } from './materials.ts'
import { movingWater, openAir, pools, sphere, type Clock } from './weather.ts'
import { bakeLight, type Lightmap } from './lightmap.ts'
import { finish, type Block, type Blocks, type Box, type Glow, type Scene } from './world.ts'
import type { Walker } from './walker.ts'

// A broad skylight illuminates most of an open room. Full-height columns
// intercept that light and put much of the room in shadow. Estimate the
// change in exposure from their surface area relative to the enclosing walls.
function skylightExposure({ space, bounds }: Scene) {
  // Mixed lighting still needs the fill from the other fixtures.
  if (!space.glows.every((g) => g.towards[2] < 0 && g.min[2] > bounds.max[2])) return 1
  const { x, y } = size(bounds)
  const columns = space.solid.filter(
    (b) =>
      b.finish === finish.concrete &&
      b.min[2] <= bounds.min[2] &&
      b.max[2] >= bounds.max[2] &&
      [0, 1].every((k) => b.min[k] > bounds.min[k] && b.max[k] < bounds.max[k])
  )
  const perimeter = columns.reduce((total, b) => {
    const d = size(b)
    return total + d.x + d.y
  }, 0)
  const shade = Math.min(1, perimeter / (x + y))
  // Split the reduction between exposure and direct light in an open room.
  return T.MathUtils.lerp(0.55, 1, shade)
}

function lightRoom(scene: T.Scene, lights: Glow[], bounds: Box, skylight: number) {
  const dims = size(bounds)
  const area = 2 * (dims.x * dims.y + dims.x * dims.z + dims.y * dims.z)
  const panels: T.RectAreaLight[] = [],
    lamps: T.PointLight[] = []
  const ambient = temperature(lights[0])
  const flux = lights.map((g) => {
    const d = size(g)
    return (
      g.strength * (vec(g.towards).lengthSq() ? Math.max(d.x * d.y, d.x * d.z, d.y * d.z) : 40000)
    )
  })
  // Adapt to the average light per square metre. Very small apertures still
  // produce darker rooms. Point fixtures and luminous panels share this scale.
  const power = area / flux.reduce((a, b) => a + b, 0)
  const gain = Math.min(12, 0.23 * power)
  const height = dims.z
  const ambientLevel = T.MathUtils.clamp(
    height / 5900,
    lights.some((g) => vec(g.towards).lengthSq()) ? 0.19 : 0.025,
    0.29
  )
  // Keep the diffuse fill in the shadows when exposure drops for a skylight.
  scene.add(new T.AmbientLight(ambient, ambientLevel / skylight))
  for (const g of lights) {
    const towards = vec(g.towards)
    const centre = middle(g).addScaledVector(towards, 2)
    if (towards.lengthSq()) {
      const d = size(g)
      const width = towards.x ? d.y : d.x
      const height = towards.z ? d.y : d.z
      const recessed = !bounds.min.every(
        (x, k) => centre.getComponent(k) >= x && centre.getComponent(k) <= bounds.max[k]
      )
      const panel = new T.RectAreaLight(
        temperature(g),
        gain * g.strength * (recessed ? 4.1 * skylight : 0.79),
        width,
        height
      )
      panel.position.copy(centre)
      panel.up.set(0, towards.z ? 1 : 0, towards.z ? 0 : 1)
      panel.lookAt(centre.clone().add(towards))
      panels.push(panel)
      scene.add(panel)
    } else {
      const lamp = new T.PointLight(
        temperature(g),
        gain * g.strength * (height <= 360 ? 13000 : 6600),
        dims.length() * 1.65
      )
      lamp.position.copy(centre)
      lamps.push(lamp)
      lamp.castShadow = true
      lamp.shadow.mapSize.set(512, 512)
      lamp.shadow.camera.near = 4
      lamp.shadow.camera.far = lamp.distance
      lamp.shadow.normalBias = 1.8
      lamp.shadow.radius = 3
      scene.add(lamp)
    }
  }
  return [...panels, ...lamps]
}

function boxes(scene: T.Scene, blocks: Block[], material: T.Material, shadows = true) {
  const geometry = new T.BoxGeometry()
  geometry.setAttribute(
    'edgeStyle',
    new T.InstancedBufferAttribute(new Float32Array(blocks.map((b) => b.chamfer)), 1)
  )
  const mesh = new T.InstancedMesh(geometry, material, blocks.length)
  blocks.forEach((b, i) => {
    const extent = size(b).max(new T.Vector3(0.2, 0.2, 0.2))
    mesh.setMatrixAt(
      i,
      new T.Matrix4().makeScale(extent.x, extent.y, extent.z).setPosition(middle(b))
    )
  })
  mesh.castShadow = shadows
  mesh.receiveShadow = shadows
  scene.add(mesh)
  return mesh
}

function raise(
  scene: T.Scene,
  blocks: Blocks,
  stair: boolean,
  scans: Scans,
  seconds: Clock,
  light?: Lightmap
) {
  const kind = (f: number) => blocks.solid.filter((b) => b.finish === f)
  const structure = boxes(
    scene,
    kind(finish.concrete),
    casting(scans, blocks, false, stair, seconds, light)
  )
  // The atlas already includes the soft indoor shadows. Only sunlight
  // needs the renderer's shadow map on these surfaces.
  structure.receiveShadow = !!blocks.sky
  const pieces = kind(finish.furniture)
  if (pieces.length) boxes(scene, pieces, casting(scans, blocks, true, stair, seconds))
  for (const [f, grey] of [
    [finish.object, 0.12],
    [finish.canvas, 0.015],
  ]) {
    const parts = kind(f)
    if (parts.length)
      boxes(scene, parts, new T.MeshStandardMaterial({ color: new T.Color(grey, grey, grey) }))
  }
  for (const g of blocks.glows) {
    const color = temperature(g).multiplyScalar(stair ? 1.6 : 14 + g.strength * 1.1)
    const panel = new T.Mesh(new T.BoxGeometry(), new T.MeshBasicMaterial({ color }))
    panel.position.copy(middle(g))
    panel.scale.copy(size(g))
    scene.add(panel)
  }
  const water = kind(finish.water)

  for (const [parts, sea] of [
    [water.filter((b) => b.max[2] <= blocks.floor - 300), true],
    [kind(finish.fallingWater), false],
  ] as const) {
    if (!parts.length) continue
    const material = movingWater(seconds, sea)
    for (const part of parts) {
      const mesh = new T.Mesh(new T.BoxGeometry(), material)
      mesh.position.copy(middle(part))
      mesh.scale.copy(size(part))
      scene.add(mesh)
    }
  }
  if (blocks.ball && light) return sphere(scene, blocks.ball, scans, seconds, light, blocks.sky)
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

export function renderer(canvas: HTMLCanvasElement, scans: Scans) {
  RectAreaLightUniformsLib.init()
  const gl = new T.WebGLRenderer({ canvas })
  const camera = new T.PerspectiveCamera(65, 1, 5, 220000)
  gl.toneMapping = T.ACESFilmicToneMapping
  gl.shadowMap.enabled = true
  gl.shadowMap.type = T.PCFSoftShadowMap
  gl.shadowMap.autoUpdate = false
  let scene = new T.Scene()
  let light: Lightmap | undefined
  const seconds = { value: 0 }
  let drops: (() => void) | undefined
  let dusk = 0,
    exposure = 1

  const hdr = gl.extensions.has('EXT_color_buffer_float')
  const target = new T.WebGLRenderTarget(1, 1, {
    type: hdr ? T.HalfFloatType : T.UnsignedByteType,
    samples: matchMedia('(pointer:coarse)').matches ? 0 : 4,
    depthTexture: new T.DepthTexture(1, 1),
    generateMipmaps: true,
    minFilter: T.LinearMipmapLinearFilter,
  })
  const post = new T.Mesh(
    new T.PlaneGeometry(2, 2),
    new T.ShaderMaterial({
      uniforms: {
        pixels: { value: target.texture },
        reflection: { value: null as T.Texture | null },
        reflectionMatrix: { value: new T.Matrix4() },
        cameraWorld: { value: camera.matrixWorld },
        level: { value: 0 },
        poolLevel: { value: 0 },
        depths: { value: target.depthTexture },
        inverseProjection: { value: camera.projectionMatrixInverse },
      },
      vertexShader: `
      varying vec2 coord;
      void main() {
        coord = uv;
        gl_Position = vec4(position.xy,0.,1.);
      }
    `,
      fragmentShader: postprocess,
    })
  )
  const screen = new T.OrthographicCamera(-1, 1, 1, -1, 0, 1)
  function resize() {
    const width = canvas.clientWidth,
      height = canvas.clientHeight
    camera.aspect = width / height
    camera.fov = T.MathUtils.clamp((360 / Math.PI) * Math.atan(1 / camera.aspect), 55, 85)
    camera.updateProjectionMatrix()
    gl.setPixelRatio(Math.min(window.devicePixelRatio, Math.sqrt(2304000 / (width * height))))
    gl.setSize(width, height, false)
    target.setSize(canvas.width, canvas.height)
  }
  resize()
  window.addEventListener('resize', resize)
  return {
    load(world: Scene) {
      dispose(scene)
      light?.dispose()
      scene = new T.Scene()
      const { space, bounds } = world
      const skylight = space.sky ? 1 : skylightExposure(world)
      const lights = space.sky ? [] : lightRoom(scene, space.glows, bounds, skylight)
      if (space.sky) openAir(scene, space.sky, bounds, seconds)
      exposure = space.sky
        ? space.sky.dawn
          ? 1.34
          : 0.54
        : skylight * (1.28 + 1.15 * (1 - T.MathUtils.smoothstep(size(bounds).z, 270, 850)))
      light = bakeLight(gl, world, lights)
      drops = raise(scene, space, false, scans, seconds, light)
      for (const stair of world.stairs) raise(scene, stair, true, scans, seconds)
      // Share a single mirrored view between the pools and the floor 12 cm above.
      const water = space.solid.filter(
        (b) => b.finish === finish.water && b.max[2] > space.floor - 300
      )
      const mirror = pools(water, space.floor, seconds, lights, space.sky?.rain, space.ball)
      const uniforms = post.material.uniforms
      uniforms.reflection.value = mirror.getRenderTarget().texture
      uniforms.reflectionMatrix.value = (
        mirror.material as T.ShaderMaterial
      ).uniforms.textureMatrix.value
      uniforms.level.value = space.floor
      uniforms.poolLevel.value = mirror.position.z
      scene.add(mirror)
      if (!hdr) {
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
      gl.toneMappingExposure = T.MathUtils.lerp(exposure, 0.64, dusk)
      gl.setRenderTarget(target)
      gl.render(scene, camera)
      gl.setRenderTarget(null)
      gl.render(post, screen)
    },
  }
}
