import * as T from 'three'
import { RectAreaLightTexturesLib } from 'three/addons/lights/RectAreaLightTexturesLib.js'
import type { Lightmap } from './lightmap.ts'
import type { Blocks } from './world.ts'
import { sunlight, vec, type Atmosphere, type Emitter } from './units.ts'
import concrete from './concrete.glsl'
import lighting from './light.glsl'
import noise from './noise.glsl'
import sky from './sky.glsl'

export async function textures() {
  const loader = new T.TextureLoader()
  const entries = await Promise.all(
    Object.entries(SCANS).map(async ([name, uri]) => {
      const map = await loader.loadAsync(uri)
      map.wrapS = map.wrapT = T.RepeatWrapping
      map.anisotropy = 4
      map.flipY = false
      if (name.endsWith('Color')) map.colorSpace = T.SRGBColorSpace
      return [name, map] as const
    })
  )
  return Object.fromEntries(entries)
}
export type Scans = Awaited<ReturnType<typeof textures>>

// The type declarations leave out the textures that init() creates.
export const ltc = RectAreaLightTexturesLib.init() as unknown as Record<string, T.Texture>

type Shader = T.WebGLProgramParametersWithUniforms
export type Lit = {
  light: Lightmap
  atmosphere: Atmosphere
  scale: number
  // The height of a raised deck whose puddles have their own mirror.
  deck?: number
  // For the emitters of each space, how much brighter they get in view.
  glows: { value: number[] }[]
}

const emitterUniforms = (emitters: Emitter[]) => {
  const both = [0, 1].map((i) => emitters[i])
  const zero = new T.Vector3()
  return {
    lampAt: { value: both.map((e) => new T.Vector4(...(e?.centre ?? zero).toArray(), e?.radius)) },
    lampAcross: { value: both.map((e) => e?.u ?? zero) },
    lampAlong: { value: both.map((e) => e?.v ?? zero) },
    lampColor: { value: both.map((e) => e?.color ?? zero) },
  }
}

// Replace the renderer's own lights, except for the sun over an open room.
// The shader has to define castNormal and occlusion where it sets the normal.
export function litSurface(
  shader: Shader,
  { light, atmosphere, scale, glows }: Lit,
  group: number,
  blocks: Blocks | undefined,
  surface: string,
  ball = false
) {
  Object.assign(shader.uniforms, light.uniforms, atmosphere, emitterUniforms(light.lights[group]), {
    ltcShape: { value: ltc.LTC_HALF_1 },
    ltcScale: { value: ltc.LTC_HALF_2 },
    lampGlow: glows[group],
    sunlight: { value: blocks?.sky ? sunlight(blocks.sky, scale) : new T.Vector3() },
  })
  const far = group > 0
  shader.vertexShader =
    `
    varying vec3 place, worldFace;
    ${ball ? '' : 'attribute float row; flat varying float atlasRow;'}
    ` +
    shader.vertexShader.replace(
      '#include <begin_vertex>',
      `
      #include <begin_vertex>
      #ifdef USE_INSTANCING
        place = (instanceMatrix * vec4(position,1.)).xyz;
      #else
        place = (modelMatrix * vec4(position,1.)).xyz;
      #endif
      worldFace = normal;
      ${ball ? '' : 'atlasRow = row;'}
      `
    )
  shader.fragmentShader =
    `
    ${ball ? '#define BALL' : ''}
    ${far ? '#define FAR_SUN' : ''}
    varying vec3 place, worldFace;
    ` +
    noise +
    sky +
    'uniform vec3 sunlight;\n' +
    shader.fragmentShader
      .replace('void main() {', lighting + '\nvoid main() {')
      .replace('#include <normal_fragment_maps>', surface)
      .replace(
        '#include <lights_fragment_begin>',
        far
          ? T.ShaderChunk.lights_fragment_begin.replace('( NUM_DIR_LIGHTS > 0 )', '0')
          : T.ShaderChunk.lights_fragment_begin.replace(
              /\? (getShadow\( directionalShadowMap[^:]*) :/,
              '? sunShadow( $1, vDirectionalShadowCoord[ i ] ) :'
            )
      )
      .replace(
        '#include <lights_fragment_end>',
        `
        #include <lights_fragment_end>
        lightSurface(place,normalize(worldFace),castNormal,occlusion,material,reflectedLight);
        `
      )
      .replace(
        '#include <opaque_fragment>',
        `
        outgoingLight=fogged(outgoingLight,cameraPosition,place);
        #include <opaque_fragment>
        `
      )
}

export function plain(grey: number, blocks: Blocks, group: number, lit: Lit) {
  const material = new T.MeshStandardMaterial({
    color: new T.Color(grey, grey, grey),
    roughness: 0.7,
  })
  material.customProgramCacheKey = () => 'plain' + Math.min(group, 1)
  material.onBeforeCompile = (shader) =>
    litSurface(
      shader,
      lit,
      group,
      blocks,
      `
      vec3 castNormal=normalize(worldFace);
      float occlusion=1.;
      normal=mat3(viewMatrix)*castNormal;
      `
    )
  return material
}

export function casting(
  scans: Scans,
  blocks: Blocks,
  piece: boolean,
  group: number,
  seconds: { value: number },
  lit: Lit
) {
  const form = piece ? 1 : blocks.form
  const wall = ['Boards', 'UprightBoards', 'Panels'][form]
  const rain = blocks.sky?.rain
  const stair = group > 0
  const material = new T.MeshStandardMaterial()
  material.customProgramCacheKey = () => (stair ? 'stair' : 'room')
  material.onBeforeCompile = (shader) => {
    Object.assign(shader.uniforms, {
      seconds,
      outside: { value: !!blocks.sky },
      staircase: { value: stair },
      form: { value: form },
      piece: { value: piece },
      damp: { value: blocks.damp / 100 },
      floorLevel: { value: blocks.floor },
      deck: { value: lit.deck ?? blocks.floor },
      wallColor: { value: scans[wall + '_Color'] },
      wallBump: { value: scans[wall + '_Normal'] },
      wallSurface: { value: scans[wall + '_Surface'] },
      floorColor: { value: scans.Floor_Color },
      floorBump: { value: scans.Floor_Normal },
      floorSurface: { value: scans.Floor_Surface },
      raining: { value: !!rain },
      shelterMin: { value: vec(rain?.shelter.min ?? [0, 0, 0]) },
      shelterMax: { value: vec(rain?.shelter.max ?? [0, 0, 0]) },
    })
    litSurface(shader, lit, group, blocks, concrete)
    const varyings = `
      varying vec3 local, halfSize;
      varying float chamfer;
    `
    shader.vertexShader =
      varyings +
      'attribute float edgeStyle;\n' +
      shader.vertexShader.replace(
        '#include <begin_vertex>',
        `
        #include <begin_vertex>
        local = mat3(instanceMatrix) * position;
        halfSize = .5 * vec3(instanceMatrix[0].x, instanceMatrix[1].y, instanceMatrix[2].z);
        chamfer = edgeStyle;
      `
      )
    shader.fragmentShader =
      varyings +
      `
      uniform sampler2D wallColor, wallBump, wallSurface, floorColor, floorBump, floorSurface;
      uniform float damp, floorLevel, deck, seconds;
      uniform int form;
      uniform bool piece, raining, outside, staircase;
      uniform vec3 shelterMin, shelterMax;
    ` +
      shader.fragmentShader
        .replace('#include <aomap_fragment>', 'reflectedLight.indirectSpecular*=1.-mirrored;')
        .replace(
          '#include <opaque_fragment>',
          `
          #include <opaque_fragment>
          // Carry the puddle mask to the reflection pass in the opaque alpha.
          gl_FragColor.a=1.-puddle;
          `
        )
  }
  return material
}
