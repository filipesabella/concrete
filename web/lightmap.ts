import * as T from 'three'
import { ltc } from './materials.ts'
import noise from './noise.glsl'
import sky from './sky.glsl'
import tracing from './lightmap.glsl'
import { emitter, sunlight, type Atmosphere, type Emitter } from './units.ts'
import { finish, type Block, type Box, type Scene } from './world.ts'

const atlasWidth = 2048

// How finely to compute the light: the size of the texels and the number of
// rays towards each emitter. The coarse light takes about a tenth of the time.
type Detail = { texel: number; rays: number }
const fine: Detail = { texel: 1, rays: 64 }
const coarse: Detail = { texel: 2, rays: 16 }
// A machine that needs longer than this for a band of the coarse light, in
// milliseconds, would take seconds to compute the fine light of a room.
const slowBand = 20
// The indirect light is stored at a quarter of the resolution.
const coarser = 4

// Mean reflectance of the finished surfaces, for the light they pass on.
const reflectance = (b: Block): [top: number, side: number] =>
  ({
    [finish.concrete]: [0.18, 0.25],
    [finish.furniture]: [0.16, 0.16],
    [finish.object]: [0.12, 0.12],
    [finish.canvas]: [0.015, 0.015],
  })[b.finish] as [number, number] ?? [0.01, 0.01]

// three.js's functions for the reflections of rectangular lights.
const physical = T.ShaderChunk.lights_physical_pars_fragment
const areaLight = physical.slice(
  physical.indexOf('vec2 LTC_Uv'),
  physical.indexOf('}', physical.indexOf('return vec3( result )')) + 1
)

type Face = { row: number; side: number; width: number; height: number; grain: number }

const covers = (b: Box, p: number[], k: number, positive: boolean, reach: number) => {
  const along = positive ? b.max[k] > p[k] && b.min[k] < p[k] + reach : b.min[k] < p[k] && b.max[k] > p[k] - reach
  return along && [0, 1, 2].every((i) => i === k || (b.min[i] < p[i] && b.max[i] > p[i]))
}

// Sides that look onto the inside of a space have something in front of them
// in most directions. The outside of a stair needs far fewer texels.
function enclosed(p: number[], solids: Box[]) {
  const walls = [0, 1, 2]
    .flatMap((k) => [true, false].map((positive) => solids.some((b) => covers(b, p, k, positive, 1500))))
    .filter(Boolean).length
  return walls >= 4
}

function facesOf(world: Scene, blocks: { block: Block; group: number }[]): Face[] {
  const { bounds } = world
  const groups = [world.space, ...world.stairs].map(({ solid }) =>
    solid.filter((b) => b.finish !== finish.fallingWater)
  )
  return blocks.flatMap(({ block, group }, row) => {
    const water = block.finish === finish.water
    return [0, 1, 2, 3, 4, 5].flatMap((side) => {
      if (water && (side !== 5 || block.max[2] <= world.space.floor - 300)) return []
      const k = side >> 1,
        u = (k + 1) % 3,
        v = (k + 2) % 3
      const width = block.max[u] - block.min[u],
        height = block.max[v] - block.min[v]
      const at = (s: number, t: number) => {
        const p = [0, 0, 0]
        p[k] = side % 2 ? block.max[k] + 1 : block.min[k] - 1
        p[u] = block.min[u] + width * s
        p[v] = block.min[v] + height * t
        return p
      }
      const away = Math.hypot(
        ...[0, 1, 2].map((i) =>
          Math.max(0, bounds.min[i] - block.max[i], block.min[i] - bounds.max[i])
        )
      )
      const inside =
        group === 0 ||
        [0.5, 0.15, 0.85].some((s) => [0.5, 0.15, 0.85].some((t) => enclosed(at(s, t), groups[group])))
      const facesRoom =
        group > 0 ||
        world.space.sky ||
        (side % 2 ? block.max[k] < bounds.max[k] : block.min[k] > bounds.min[k])
      // Floors show the sharpest shadows, and light changes quickly along the
      // narrow walls of a stair.
      const fine = group ? 0.4 : side === 5 ? 0.5 : 1
      const grain = (inside && facesRoom ? fine : 4) * (group ? 1 : Math.max(1, away / 600))
      return [{ row, side, width, height, grain }]
    })
  })
}

// Fill rows of similar height. Rectangles start and end on whole texels of
// the coarser indirect light, which shares the layout.
function pack(faces: Face[], texel: number) {
  const whole = (x: number) =>
    Math.min(atlasWidth, coarser * Math.max(1, Math.round(x / coarser)))
  const sized = faces
    .map((f) => ({ ...f, w: whole(f.width / (texel * f.grain)), h: whole(f.height / (texel * f.grain)) }))
    .sort((a, b) => b.h - a.h || b.w - a.w)
  let x = 0,
    y = 0,
    shelf = 0
  const placed = sized.map((f) => {
    if (x + f.w > atlasWidth) {
      x = 0
      y += shelf
      shelf = 0
    }
    shelf = Math.max(shelf, f.h)
    const rect = [x, y, f.w, f.h]
    x += f.w
    return { row: f.row, side: f.side, rect }
  })
  return { placed, height: y + shelf }
}

function layout(faces: Face[], limit: number, finest: number) {
  const area = faces.reduce((sum, f) => sum + (f.width * f.height) / f.grain ** 2, 0)
  const attempt = (texel: number): ReturnType<typeof pack> => {
    const packed = pack(faces, texel)
    return packed.height <= limit ? packed : attempt(texel * 1.08)
  }
  return attempt(Math.max(finest, Math.sqrt(area / (atlasWidth * limit * 0.9))))
}

// A bounding volume hierarchy in depth-first order. Each node knows where to
// continue when a ray misses it, so the shader needs no stack.
function hierarchy(boxes: { box: Box; id: number }[]) {
  const low: number[] = [],
    high: number[] = []
  const add = (part: { box: Box; id: number }[]) => {
    const index = low.length / 4
    const min = [0, 1, 2].map((k) => Math.min(...part.map(({ box }) => box.min[k])))
    const max = [0, 1, 2].map((k) => Math.max(...part.map(({ box }) => box.max[k])))
    low.push(...min, part.length === 1 ? part[0].id : -1)
    high.push(...max, 0)
    if (part.length > 1) {
      const centre = (b: Box, k: number) => b.min[k] + b.max[k]
      const spread = [0, 1, 2].map((k) => {
        const all = part.map(({ box }) => centre(box, k))
        return Math.max(...all) - Math.min(...all)
      })
      const k = spread.indexOf(Math.max(...spread))
      const sorted = [...part].sort((a, b) => centre(a.box, k) - centre(b.box, k))
      add(sorted.slice(0, sorted.length >> 1))
      add(sorted.slice(sorted.length >> 1))
    }
    high[index * 4 + 3] = low.length / 4
  }
  add(boxes)
  return { data: Float32Array.from([...low, ...high]), count: low.length / 4 }
}

function table(data: Float32Array, width: number, height: number) {
  const texture = new T.DataTexture(data, width, height, T.RGBAFormat, T.FloatType)
  texture.needsUpdate = true
  return texture
}

function bake(
  detail: Detail,
  gl: T.WebGLRenderer,
  world: Scene,
  scale: number,
  atmosphere: Atmosphere,
  type: T.TextureDataType,
  timed: boolean
) {
  const { space, stairs } = world
  const spaces = [space, ...stairs]
  const blocks = spaces.flatMap(({ solid }, group) =>
    solid.filter((b) => b.finish !== finish.fallingWater).map((block) => ({ block, group }))
  )
  const rows = new Map(blocks.map(({ block }, row) => [block, row]))
  const faces = facesOf(world, blocks)
  const ballRows = space.ball ? 128 / detail.texel : 0
  const limit = atlasWidth / detail.texel ** 2 - ballRows
  const { placed, height } = layout(faces, limit, 5 * detail.texel)
  const atlasHeight = height + ballRows
  const ballRect = new T.Vector4(0, height, 2 * ballRows, ballRows)

  const lights: Emitter[][] = spaces.map(({ glows }) => glows.slice(0, 2).map((g) => emitter(g, scale)))
  // The first emitter of each space, and how many it has.
  const owned = lights.map((own, i) => [lights.slice(0, i).flat().length, own.length])

  const columns = 9
  // Mean roughness of the surfaces that face up.
  const roughness = (b: Block) => (b.finish === finish.water ? 0.1 : space.sky?.rain ? 0.4 : 0.55)
  const data = new Float32Array(columns * 4 * blocks.length)
  blocks.forEach(({ block, group }, row) => {
    const [top, side] = reflectance(block)
    data.set([...block.min, top, ...block.max, side, group, ...owned[group], roughness(block)], (row * columns + 6) * 4)
  })
  for (const { row, side, rect } of placed) data.set(rect, (row * columns + side) * 4)
  const faceTable = table(data, columns, blocks.length)

  const tree = hierarchy(
    blocks.map(({ block }, row) => ({
      box: block,
      id: row + (block.finish === finish.water ? 10000 : 0),
    }))
  )
  const nodes = table(tree.data, tree.count, 2)
  const listed = lights.flatMap((all, group) => all.map((light, slot) => ({ light, group, slot })))
  const emitters = table(
    Float32Array.from([
      ...listed.flatMap(({ light: { centre, u, v, color, radius }, group, slot }) => [
        ...centre.toArray(), radius,
        ...u.toArray(), slot,
        ...v.toArray(), 0,
        ...color.toArray(), group,
      ]),
      ...(listed.length ? [] : new Array(16).fill(0)),
    ]),
    4,
    Math.max(1, listed.length)
  )

  const targetOf = (count: number, part: number) =>
    new T.WebGLRenderTarget(atlasWidth / part, atlasHeight / part, {
      count,
      type,
      depthBuffer: false,
      magFilter: T.LinearFilter,
      minFilter: T.LinearFilter,
    })
  const quads = new T.InstancedBufferGeometry()
  quads.setAttribute('position', new T.Float32BufferAttribute([0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0], 3))
  quads.setIndex([0, 1, 2, 2, 1, 3])
  quads.setAttribute(
    'cell',
    new T.InstancedBufferAttribute(
      Float32Array.from([
        ...placed.flatMap(({ rect }) => rect),
        ...(space.ball ? ballRect.toArray() : []),
      ]),
      4
    )
  )
  quads.setAttribute(
    'owner',
    new T.InstancedBufferAttribute(
      Float32Array.from([
        ...placed.flatMap(({ row, side }) => [row, side]),
        ...(space.ball ? [blocks.length, 0] : []),
      ]),
      2
    )
  )
  quads.instanceCount = placed.length + (space.ball ? 1 : 0)
  const uniforms = {
    faceTable: { value: faceTable },
    nodes: { value: nodes },
    emitters: { value: emitters },
    ball: {
      value: space.ball
        ? new T.Vector4(...space.ball.centre, space.ball.radius)
        : new T.Vector4(),
    },
    ballRect: { value: ballRect },
    blockCount: { value: blocks.length },
    nodeCount: { value: tree.count },
    emitterCount: { value: listed.length },
    sunlight: { value: space.sky?.dawn ? sunlight(space.sky, scale) : new T.Vector3() },
    seaColor: { value: new T.Vector3(0.012, 0.016, 0.018).multiplyScalar(atmosphere.air.value.x) },
    seconds: { value: 0 },
    ownRays: { value: detail.rays },
    atlas: { value: new T.Vector2(atlasWidth, atlasHeight) },
    ...atmosphere,
  }
  const step = (defines: Record<string, number>, extra: Record<string, T.IUniform> = {}) => {
    const mesh = new T.Mesh(
      quads,
      new T.ShaderMaterial({
        glslVersion: T.GLSL3,
        depthTest: false,
        depthWrite: false,
        side: T.DoubleSide,
        defines,
        uniforms: { ...uniforms, ...extra },
        vertexShader: `
          in vec4 cell;
          in vec2 owner;
          uniform vec2 atlas;
          flat out int block;
          flat out ivec2 facing;
          out vec2 spot;
          out vec4 limits;
          void main() {
            block=int(owner.x+.5);
            int side=int(owner.y+.5);
            facing=ivec2(side/2,side%2);
            spot=position.xy;
            #ifdef PART
              limits=vec4(cell.xy,cell.xy+cell.zw)/float(PART);
            #endif
            gl_Position=vec4((cell.xy+spot*cell.zw)/atlas*2.-1.,0.,1.);
          }
        `,
        fragmentShader: `#include <common>\n${areaLight}${noise}${sky}${tracing}`,
      })
    )
    mesh.frustumCulled = false
    return mesh
  }
  const flat = new T.Camera()
  const context = gl.getContext()
  // Submit slow passes in bands. One long draw could stall the whole screen.
  const run = (mesh: T.Mesh, target: T.WebGLRenderTarget, bands: number, count = bands) => {
    const span = Math.ceil(target.height / bands)
    target.scissorTest = true
    for (let y = 0; y < Math.min(target.height, span * count); y += span) {
      target.scissor.set(0, y, target.width, span)
      gl.setRenderTarget(target)
      gl.render(mesh, flat)
      context.flush()
    }
    target.scissorTest = false
    gl.setRenderTarget(null)
  }
  const smooth = (source: T.WebGLRenderTarget, part: number, stride: number, sharpness: number) => {
    const maps = source.textures.length
    const mesh = step(
      { SMOOTH: 1, MAPS: maps, PART: part },
      { source: { value: source.textures }, stride: { value: stride } }
    )
    mesh.material.defines.SHARPNESS = sharpness.toFixed(3)
    const target = targetOf(maps, part)
    run(mesh, target, 1)
    mesh.material.dispose()
    source.dispose()
    return target
  }

  const directStep = step({ DIRECT: 1, CROSS_RAYS: 32, SUN_RAYS: 24, CORNER_RAYS: 24 })
  const rough = targetOf(4, 1)
  const bands = 8
  run(directStep, rough, bands)
  // The first draw also compiles the shader, so time a second one.
  const timeBand = () => {
    const pixel = new T.WebGLRenderTarget(1, 1)
    const wait = () => {
      gl.setRenderTarget(pixel)
      context.readPixels(0, 0, 1, 1, context.RGBA, context.UNSIGNED_BYTE, new Uint8Array(4))
      gl.setRenderTarget(null)
    }
    wait()
    const start = performance.now()
    run(directStep, rough, bands, 1)
    // Reading a pixel back waits for the work before it.
    wait()
    pixel.dispose()
    return performance.now() - start
  }
  const bandTime = timed ? timeBand() : 0
  directStep.material.dispose()
  const direct = smooth(rough, 1, 1, 1.2)

  const bounced = [48, 64, 192].reduce<T.WebGLRenderTarget | undefined>((previous, rays, i, { length }) => {
    const gather = step(
      { GATHER: 1, RAYS: rays, SHEEN: i === length - 1 ? 1 : 0 },
      {
        direct: { value: direct.textures[2] },
        shadowed: { value: direct.textures[0] },
        ltcShape: { value: ltc.LTC_HALF_1 },
        ltcScale: { value: ltc.LTC_HALF_2 },
        bounced: { value: previous?.textures[0] ?? direct.textures[2] },
        first: { value: !previous },
      }
    )
    const target = targetOf(3, coarser)
    run(gather, target, 16)
    gather.material.dispose()
    previous?.dispose()
    return smooth(smooth(target, coarser, 1, 0.3), coarser, 2, 0.5)
  }, undefined)!
  quads.dispose()
  nodes.dispose()
  emitters.dispose()

  const rectOf = (block: Block, side: number) => {
    const start = (rows.get(block)! * columns + side) * 4
    return Array.from(data.subarray(start, start + 4))
  }
  return {
    bandTime,
    rows,
    rectOf,
    lights,
    uniforms: {
      faceTable: { value: faceTable },
      shadowAtlas: { value: direct.textures[0] },
      crossAtlas: { value: direct.textures[1] },
      totalAtlas: { value: direct.textures[2] },
      slantAtlas: { value: direct.textures[3] },
      bounceAtlas: { value: bounced.textures[0] },
      leanAtlas: { value: bounced.textures[1] },
      skimAtlas: { value: bounced.textures[2] },
      ballRect: { value: ballRect },
    },
    dispose() {
      for (const item of [faceTable, direct, bounced]) item.dispose()
    },
  }
}
export type Lightmap = ReturnType<typeof bake>

// Computes the light of one room after another, as finely as the machine can
// do without a long wait. The first room shows how fast it is.
export function baker(gl: T.WebGLRenderer, type: T.TextureDataType) {
  let detail: Detail | undefined
  return (world: Scene, scale: number, atmosphere: Atmosphere) => {
    const at = (d: Detail, timed = false) => bake(d, gl, world, scale, atmosphere, type, timed)
    if (detail) return at(detail)
    const trial = at(coarse, true)
    detail = trial.bandTime > slowBand ? coarse : fine
    if (detail === coarse) return trial
    trial.dispose()
    return at(detail)
  }
}
