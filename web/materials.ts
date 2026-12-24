import * as T from 'three'
import type { Lightmap } from './lightmap.ts'
import type { Blocks, Box, Glow, Point } from './world.ts'
import concrete from './concrete.glsl'
import doorway from './doorway.glsl'
import noise from './noise.glsl'

export const vec = (p: Point) => new T.Vector3(...p)
export const size = (b: Box) => vec(b.max).sub(vec(b.min))
export const middle = (b: Box) => vec(b.min).lerp(vec(b.max), 0.5)
export const skyDirection = (sun: Point) => vec(sun).add(new T.Vector3(0.25, 0.25, 0.16)).normalize()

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

export function temperature(g: Glow) {
  const warm = new T.Color(1, 0.43, 0.15)
  const white = new T.Color(1, 0.93, 0.87)
  const cool = new T.Color(0.64, 0.76, 1)
  if (g.kelvin >= 6500) return new T.Color(0.87, 0.89, 1).lerp(cool, (g.kelvin - 6500) / 1700)
  return g.kelvin < 5500
    ? warm.lerp(white, (g.kelvin - 2800) / 2700)
    : white.lerp(cool, (g.kelvin - 5500) / 2700)
}

export function casting(
  scans: Scans,
  blocks: Blocks,
  piece: boolean,
  stair: boolean,
  seconds: { value: number },
  light?: Lightmap,
  seaLevel?: number
) {
  const form = piece ? 1 : blocks.form
  const wall = ['Boards', 'UprightBoards', 'Panels'][form]
  const rain = blocks.sky?.rain
  const material = new T.MeshStandardMaterial()
  const doors = light?.doorways.length ?? 0
  material.customProgramCacheKey = () => (stair ? 'stair' : piece ? 'furniture' : 'room') + doors
  material.onBeforeCompile = (shader) => {
    Object.assign(shader.uniforms, {
      seconds,
      outside: { value: !!blocks.sky },
      staircase: { value: stair },
      form: { value: form },
      piece: { value: piece },
      damp: { value: blocks.damp / 100 },
      floorLevel: { value: blocks.floor },
      seaLevel: { value: seaLevel ?? blocks.floor },
      skyDirection: { value: blocks.sky ? skyDirection(blocks.sky.sun) : new T.Vector3() },
      wallColor: { value: scans[wall + '_Color'] },
      wallBump: { value: scans[wall + '_Normal'] },
      wallSurface: { value: scans[wall + '_Surface'] },
      floorColor: { value: scans.Floor_Color },
      floorBump: { value: scans.Floor_Normal },
      floorSurface: { value: scans.Floor_Surface },
      raining: { value: !!rain },
      rainBounds: {
        value: rain
          ? new T.Vector4(rain.min[0], rain.min[1], rain.max[0], rain.max[1])
          : new T.Vector4(),
      },
      shelterMin: { value: vec(rain?.shelter.min ?? [0, 0, 0]) },
      shelterMax: { value: vec(rain?.shelter.max ?? [0, 0, 0]) },
    })
    const varyings = `
      varying vec3 place, local, halfSize, worldFace;
      varying float chamfer;
    `
    shader.vertexShader =
      varyings +
      'attribute float edgeStyle;\n' +
      shader.vertexShader.replace(
        '#include <begin_vertex>',
        `
        #include <begin_vertex>
        place = (instanceMatrix * vec4(position,1.)).xyz;
        local = mat3(instanceMatrix) * position;
        halfSize = .5 * vec3(instanceMatrix[0].x, instanceMatrix[1].y, instanceMatrix[2].z);
        worldFace = normal;
        chamfer = edgeStyle;
      `
      )
    shader.fragmentShader =
      varyings +
      noise +
      `
      uniform sampler2D wallColor, wallBump, wallSurface, floorColor, floorBump, floorSurface;
      uniform float damp, floorLevel, seaLevel, seconds;
      uniform vec3 skyDirection;
      uniform int form;
      uniform bool piece, raining, outside, staircase;
      uniform vec4 rainBounds;
      uniform vec3 shelterMin, shelterMax;
    ` +
      shader.fragmentShader.replace('#include <normal_fragment_maps>', concrete)
    if (light && !stair) {
      shader.uniforms.faceTable = { value: light.lookup }
      shader.vertexShader =
        'uniform highp sampler2D faceTable; varying vec2 lightingUV; varying vec4 limits;\n' +
        shader.vertexShader.replace(
          '#include <begin_vertex>',
          `
          #include <begin_vertex>
          int axis=abs(normal.x)>.5 ? 0 : abs(normal.y)>.5 ? 1 : 2;
          int side=axis*2+int(normal[axis]>0.);
          vec4 rect=texelFetch(faceTable,ivec2(side,gl_InstanceID),0);
          vec2 uvFace=(axis==0 ? position.yz : axis==1 ? position.xz : position.xy)+.5;
          lightingUV=rect.xy+uvFace*rect.zw;
          limits=vec4(rect.xy,rect.xy+rect.zw);
        `
        )
      shader.fragmentShader = litSurface(shader.fragmentShader)
        .replace(
          '#include <opaque_fragment>',
          `
          // A thin film on exposed concrete catches the overcast sky even
          // between the patches of water that reflect a sharp image.
          if (raining && top) outgoingLight+=.45*rainAmount*reflectedLight.indirectDiffuse;
          // Less light bounces back from the walls under a gallery.
          outgoingLight*=1.-shade*(top ? .31 : wall ? .55 : .13);
          // Beyond the lightmap, the bright side of the cloud cover gives
          // each exposed wall a different share of the diffuse sky.
          if (offshore && wall) {
            float skylight=.96+.51*dot(face,skyDirection);
            float skyView=mix(.61,1.,smoothstep(0.,1800.,place.z-seaLevel));
            outgoingLight*=skylight*skyView;
          }
          #include <opaque_fragment>
          // Carry the puddle mask to the reflection pass in the opaque alpha.
          gl_FragColor.a=1.-puddle;
        `
        )
        .replace(
          '#include <fog_fragment>',
          `
          #ifdef USE_FOG
            if (offshore) {
              // Radial distance keeps the haze fixed while turning. The
              // upper storeys rise out of the denser mist at sea level.
              float altitude=max(0.,place.z-seaLevel);
              float density=fogDensity*mix(.87,.64,smoothstep(0.,4200.,altitude));
              float opticalDepth=length(vViewPosition)*density;
              gl_FragColor.rgb=mix(gl_FragColor.rgb,fogColor,1.-exp(-opticalDepth*opticalDepth));
            } else {
              #include <fog_fragment>
            }
          #endif
          `
        )
    }
    // Each stair keeps its own two lights as the space beyond it changes.
    if (stair) {
      shader.uniforms.landing = { value: blocks.glows.map(middle) }
      shader.uniforms.lamp = {
        value: blocks.glows.map((g) => temperature(g).multiplyScalar(g.strength)),
      }
      shader.fragmentShader =
        'uniform vec3 landing[2], lamp[2];\n' +
        shader.fragmentShader.replace(
          '#include <opaque_fragment>',
          `
          vec3 light = vec3(.005,.006,.008);
          for (int i=0; i<2; i++) {
            vec3 delta = landing[i] - place;
            float facing = max(dot(normal, mat3(viewMatrix) * normalize(delta)), 0.);
            light += lamp[i] * (.06 + facing) / (1. + dot(delta,delta) / 2500.);
          }
          // The outer stair shell may be visible above a parapet.
          #ifdef USE_FOG
            float exterior = smoothstep(980.,1700.,length(vViewPosition));
            outgoingLight=mix(light*tint,outgoingLight*.63,exterior);
          #else
            outgoingLight = light*tint;
          #endif
          #include <opaque_fragment>
        `
        )
    }
    if (light) {
      shader.uniforms.doors = { value: light.doorways }
      shader.uniforms.visibilityMap = { value: light.map.texture }
      shader.uniforms.bounceRange = light.bounceRange
      shader.fragmentShader =
        `#define DOORS ${doors}\n` +
        (stair ? 'uniform sampler2D visibilityMap; uniform float bounceRange;\n' : '') +
        shader.fragmentShader
          .replace('void main() {', doorway + '\nvoid main() {')
          .replace(
            '#include <aomap_fragment>',
            'vec3 roomFill=reflectedLight.indirectDiffuse;\n#include <aomap_fragment>'
          )
          .replace(
            '#include <opaque_fragment>',
            `
            outgoingLight=mix(outgoingLight,roomFill*spill.x,spill.y);
            #include <opaque_fragment>
            `
          )
    }
  }
  return material
}

export function litSurface(source: string) {
  return (
    'uniform sampler2D visibilityMap; uniform float bounceRange; varying vec2 lightingUV; varying vec4 limits;\n' +
    source
      .replace(
        '#include <lights_fragment_begin>',
        `
          vec2 st = lightingUV/vec2(textureSize(visibilityMap,0));
          vec4 lighting = lightingUV.x==0. ? vec4(1.,1.,1.,.5) : texture2D(visibilityMap,st);
          ${T.ShaderChunk.lights_fragment_begin
            .replace(
              'rectAreaLight = rectAreaLights[ i ];',
              'rectAreaLight = rectAreaLights[ i ]; rectAreaLight.color *= lighting[ i ];'
            )
            .replace(
              'getPointLightInfo( pointLight, geometryPosition, directLight );',
              'getPointLightInfo( pointLight, geometryPosition, directLight ); directLight.color *= lighting[ UNROLLED_LOOP_INDEX + NUM_RECT_AREA_LIGHTS ];'
            )}
        `
      )
      .replace(
        '#include <aomap_fragment>',
        `
          #include <aomap_fragment>
          #if NUM_RECT_AREA_LIGHTS + NUM_POINT_LIGHTS > 0
            // Filter diffuse light without bleeding between faces in the atlas.
            vec2 indirect=lighting.ba;
            for(int i=0;i<4;i++) {
              vec2 tap=vec2(i%2,i/2)*3.-1.5;
              vec2 q=clamp(lightingUV+tap,limits.xy,limits.zw);
              indirect+=textureLod(visibilityMap,q/vec2(textureSize(visibilityMap,0)),0.).ba;
            }
            indirect/=5.;
            // Only the ambient fill needs occlusion. The traced bounce and
            // direct light already account for the neighbouring surfaces.
            #if NUM_RECT_AREA_LIGHTS > 0
              float fill=.52;
              vec3 bounceColor=rectAreaLights[0].color;
            #else
              float fill=.8;
              vec3 bounceColor=pointLights[0].color;
            #endif
            reflectedLight.indirectDiffuse*=mix(fill,1.,smoothstep(.2,.94,indirect.x));
            reflectedLight.indirectDiffuse+=diffuseColor.rgb*bounceColor
              /max(.01,bounceColor.r)*(.15*indirect.y*bounceRange);
          #else
            float openSpace = smoothstep(.02,.94,lighting.b);
            float skyLight = clamp(lighting.a*1.6,0.,1.);
            reflectedLight.indirectDiffuse *= .29+.15*openSpace+.67*skyLight;
          #endif
        `
      )
  )
}
