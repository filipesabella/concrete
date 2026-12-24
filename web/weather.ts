import * as T from 'three'
import { Reflector } from 'three/addons/objects/Reflector.js'
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js'
import { litSurface, middle, size, vec, type Scans } from './materials.ts'
import type { Ball, Box, Rain, Sky } from './world.ts'
import noise from './noise.glsl'
import surface from './sphere.glsl'
import type { Lightmap } from './lightmap.ts'

export type Clock = { value: number }
const output = `
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
`
const vertexShader = `
  varying vec3 place;
  void main() {
    place = (modelMatrix * vec4(position,1.)).xyz;
    gl_Position = projectionMatrix * viewMatrix * vec4(place,1.);
  }
`

export function openAir(scene: T.Scene, sky: Sky, bounds: Box, seconds: Clock) {
  const centre = middle(bounds)
  const sun = vec(sky.sun)
    .add(new T.Vector3(0.25, 0.25, 0.16))
    .normalize()
  const strength = 0.55 + sky.strength / 100
  const fog = sky.dawn ? new T.Color(0.78, 0.62, 0.56) : new T.Color(0.72, 0.79, 0.9)
  scene.fog = new T.FogExp2(fog.multiplyScalar(strength), sky.rain ? 0.000066 : 0.000027)
  const dome = new T.Mesh(
    new T.SphereGeometry(195000, 48, 24),
    new T.ShaderMaterial({
      side: T.BackSide,
      depthWrite: false,
      uniforms: {
        seconds,
        sun: { value: sun },
        dawn: { value: sky.dawn },
        power: { value: strength },
      },
      vertexShader,
      fragmentShader:
        noise +
        `
      varying vec3 place;
      uniform float seconds, power;
      uniform bool dawn;
      uniform vec3 sun;
      void main() {
        vec3 ray = normalize(place - cameraPosition);
        float up = max(ray.z,0.);
        vec2 p = ray.xy / (up + .18) + seconds * .004;
        float bank = field(p * 1.3,1)*.7 + field(p * 4.,9)*.3;
        float cover = mix(1.,.84 + .32 * bank,smoothstep(0.,.16,up));
        vec3 sky = vec3(.73,.84,1.07) * (1.04 + .23 * pow(up,.7)) * cover;
        if (dawn) {
          float facing = dot(normalize(ray.xy),normalize(sun.xy)) * .5 + .5;
          vec3 horizon = mix(vec3(.5,.42,.44),vec3(2.6,1.35,.62),pow(facing,3.));
          sky = mix(vec3(.41,.37,.45) * cover, horizon, exp(-5.*up));
          sky += vec3(1.1,.5,.3) * smoothstep(.35,.8,bank) * exp(-up*1.8) * facing*facing;
        }
        gl_FragColor = vec4(sky * power * (dawn ? .68 : .71),1.);
        ${output}
      }
    `,
    })
  )
  dome.position.copy(centre)
  scene.add(dome)
  const fill = new T.HemisphereLight(
    sky.dawn ? 0xffeff0 : 0xdce9fa,
    sky.dawn ? 0xb6a4a0 : 0x9ca5aa,
    sky.dawn ? 0.93 : 2.7
  )
  fill.position.set(0, 0, 1)
  scene.add(fill)
  if (sky.dawn) {
    const light = new T.DirectionalLight(new T.Color(1, 0.76, 0.5), 5.3 * strength)
    const extent = size(bounds).length() * 0.65
    light.position.copy(centre).addScaledVector(sun, extent * 2)
    light.target.position.copy(centre)
    light.castShadow = true
    light.shadow.mapSize.set(2048, 2048)
    Object.assign(light.shadow.camera, {
      left: -extent,
      right: extent,
      top: extent,
      bottom: -extent,
      near: 1,
      far: extent * 4,
    })
    light.shadow.camera.updateProjectionMatrix()
    light.shadow.normalBias = 1.8
    scene.add(light, light.target)
  }
  if (sky.rain) scene.add(rainfall(sky.rain, seconds))
}

function rainfall(rain: Rain, seconds: Clock) {
  // A repeatable field of falling streaks. Keep them out of the stair enclosures.
  const extent = size(rain)
  const positions = []
  let seed = 42
  const random = () => T.MathUtils.seededRandom(seed++)
  for (let i = 0; i < 12000; i++) {
    const x = rain.min[0] - 550 + random() * (extent.x + 1100)
    const y = rain.min[1] - 550 + random() * (extent.y + 1100)
    const z = random() * (extent.z + 2000)
    positions.push(x, y, z, x, y, z)
  }
  const geometry = new T.BufferGeometry()
  geometry.setAttribute('position', new T.Float32BufferAttribute(positions, 3))
  const rainLines = new T.LineSegments(
    geometry,
    new T.ShaderMaterial({
      transparent: true,
      depthWrite: false,
      uniforms: {
        seconds,
        low: { value: vec(rain.min) },
        high: { value: vec(rain.max) },
        dryMin: { value: vec(rain.shelter.min) },
        dryMax: { value: vec(rain.shelter.max) },
        walls: { value: new T.Vector4().fromArray(rain.walls) },
      },
      vertexShader: `
      uniform float seconds;
      uniform vec3 low, high, dryMin, dryMax;
      uniform vec4 walls;
      varying float opacity;
      void main(){
        vec3 p = position;
        p.z = low.z + mod(p.z - seconds * (200. + fract(p.x) * 80.), high.z - low.z + 2000.);
        float base = low.z;
        if (p.y > high.y) base = walls.x;
        if (p.x > high.x) base = walls.y;
        if (p.y < low.y) base = walls.z;
        if (p.x < low.x) base = walls.w;
        if (all(greaterThan(p.xy,dryMin.xy)) && all(lessThan(p.xy,dryMax.xy))) base = dryMax.z;
        opacity = p.z < base ? 0. : .065 * (1.-smoothstep(600.,2800.,distance(p,cameraPosition)));
        p.z += float(gl_VertexID % 2) * 14.;
        gl_Position = projectionMatrix * viewMatrix * vec4(p,1.);
      }
    `,
      fragmentShader: 'varying float opacity; void main(){ gl_FragColor=vec4(.8,.87,1.,opacity); }',
    })
  )
  rainLines.frustumCulled = false
  return rainLines
}

// grain([index, 0], 900) in noise.glsl, kept in sync with both water surfaces.
function leaves(index: number) {
  const lattice = (i: number) => (Math.imul(i, 1664525) + 1013904223) | 0
  let x = lattice(index),
    y = lattice(0),
    z = lattice(900)
  x += Math.imul(z, y)
  y += Math.imul(x, z)
  z += Math.imul(y, x)
  const jitter = ((x + Math.imul(y, z)) >>> 16) / 65535
  return (index + 0.6 * jitter) * 2.2
}

function flight(h: number) {
  return Math.sqrt((2 * h) / 981)
}
function delay(ball: Ball) {
  return flight(ball.dripping!.from - ball.centre[2] - ball.radius) + (Math.PI * ball.radius) / 55
}

export function sphere(
  scene: T.Scene,
  ball: Ball,
  scans: Scans,
  seconds: Clock,
  light: Lightmap,
  sky?: Sky
) {
  const [x, y, z] = ball.centre
  const material = new T.MeshStandardMaterial()
  material.onBeforeCompile = (shader) => {
    const shelter = sky?.rain?.shelter
    Object.assign(shader.uniforms, {
      seconds,
      radius: { value: ball.radius },
      outside: { value: !!sky },
      dripping: { value: !!ball.dripping },
      raining: { value: !!sky?.rain },
      dryMin: { value: vec(shelter?.min ?? [0, 0, 0]).sub(vec(ball.centre)) },
      dryMax: { value: vec(shelter?.max ?? [0, 0, 0]).sub(vec(ball.centre)) },
      landing: { value: ball.dripping ? flight(ball.dripping.from - z - ball.radius) : 0 },
      scan: { value: scans.Floor_Color },
      surfaceMap: { value: scans.Floor_Surface },
      bumpScan: { value: scans.Floor_Normal },
      visibilityMap: { value: light.map.texture },
      bounceRange: light.bounceRange,
      rect: { value: light.sphereRect },
    })
    shader.vertexShader =
      `
      varying vec3 local;
      uniform vec4 rect;
      varying vec2 lightingUV;
      varying vec4 limits;
    ` +
      shader.vertexShader.replace(
        '#include <begin_vertex>',
        `
      #include <begin_vertex>
      local = position;
      lightingUV=rect.xy+clamp(uv,0.,1.)*rect.zw;
      limits=vec4(rect.xy,rect.xy+rect.zw);
    `
      )
    shader.fragmentShader =
      noise +
      `
      varying vec3 local;
      uniform sampler2D scan,surfaceMap,bumpScan;
      uniform bool dripping, raining, outside;
      uniform vec3 dryMin,dryMax;
      uniform float seconds,radius,landing;
    ` +
      litSurface(shader.fragmentShader.replace('#include <normal_fragment_maps>', surface)).replace(
        '#include <opaque_fragment>',
        `
        // A wet curved surface picks up the overcast sky along its rim.
        if (raining) {
          float rim=pow(1.-saturate(dot(normal,normalize(vViewPosition))),3.);
          outgoingLight+=vec3(.052,.065,.082)*(.12+rim)*smoothstep(-.45,.65,outward.z);
        }
        #include <opaque_fragment>
      `
      )
  }
  const orb = new T.Mesh(new T.SphereGeometry(ball.radius, 64, 48), material)
  orb.position.set(x, y, z)
  orb.castShadow = true
  orb.receiveShadow = !!sky
  scene.add(orb)
  if (!ball.dripping) return
  const fall = (from: number, to: number, start: number) => {
    const drop = new T.Mesh(
      new T.SphereGeometry(1.45, 8, 8),
      new T.MeshBasicMaterial({ color: 0xc2d5dd })
    )
    drop.scale.z = 2.5
    scene.add(drop)
    return () => {
      const now = seconds.value - start
      const n = Math.floor(now / 2.2)
      const t = now - leaves(now < leaves(n) ? n - 1 : n)
      drop.position.set(x, y, from - 490.5 * t * t)
      drop.visible = drop.position.z >= to
    }
  }
  const first = fall(ball.dripping.from, z + ball.radius, 0)
  const second = fall(z - ball.radius, ball.dripping.water, delay(ball))
  return () => {
    first()
    second()
  }
}

// All pools share one water level and one reflection pass.
export function pools(
  boxes: Box[],
  floor: number,
  seconds: Clock,
  lights: (T.RectAreaLight | T.PointLight)[],
  rain?: Rain,
  ball?: Ball
) {
  const level = boxes[0]?.max[2] ?? floor
  const geometry = !boxes.length
    ? new T.PlaneGeometry(1, 1)
    : mergeGeometries(
        boxes.map((b) => {
          const { x, y } = size(b)
          const c = middle(b)
          return new T.PlaneGeometry(x, y).translate(c.x, c.y, 0)
        })
      )
  const arrival = ball?.dripping ? delay(ball) + flight(ball.centre[2] - ball.radius - level) : 0
  // Approximate the diffuse light below each opening. The generator provides
  // at most two lights per room, a main source and an optional accent.
  const sources = [0, 1].map((i) => {
    const light = lights[i]
    if (!light) return new T.Vector4(0, 0, 0, 0)
    const area = light instanceof T.RectAreaLight ? light.width * light.height : 1
    return new T.Vector4(...light.position.toArray(), (light.intensity * area) / Math.PI)
  })
  const mirror = new Reflector(geometry, {
    textureWidth: 1024,
    textureHeight: 576,
    multisample: 0,
    shader: {
      uniforms: {
        textureMatrix: { value: null },
        tDiffuse: { value: null },
        color: { value: null },
      },
      vertexShader: `
        uniform mat4 textureMatrix;
        varying vec4 projected;
        varying vec2 p;
        void main(){
          p = position.xy;
          projected = textureMatrix * vec4(position,1.);
          gl_Position = projectionMatrix * modelViewMatrix * vec4(position,1.);
        }
      `,
      fragmentShader:
        noise +
        `
        varying vec4 projected;
        varying vec2 p;
        uniform sampler2D tDiffuse;
        uniform float seconds, arrival, waterLevel;
        uniform vec2 impact;
        uniform bool raining;
        uniform vec4 dry, sources[2];
        void main(){
          float pixel=max(fwidth(p.x),fwidth(p.y));
          vec2 ripple=slopeAt(p/120.+seconds*vec2(.05,.08),4)*.006
                      +slopeAt(p/34.+seconds*vec2(-.12,.07),5)*.004*clamp(1.5-pixel/17.,0.,1.);
          if (raining && !(all(greaterThan(p,dry.xy)) && all(lessThan(p,dry.zw))))
            ripple+=rings(p.yx,seconds,pixel).yx*.72;
          if(arrival > 0.) {
            float away=max(.01,length(p-impact));
            for (int i=0;i<4;i++) {
              float t=dropAge(seconds-arrival,i);
              if(t<=0.) continue;
              float d=away-t*34.;
              ripple += (p-impact)/away*sin(d*.62)*exp(-d*d*.008/(1.+t)-t*.85)
                      *clamp(t*8.,0.,1.)/sqrt(1.+away/25.)*clamp(1.6-pixel/5.,0.,1.);
            }
          }
          vec3 eye=normalize(cameraPosition-vec3(p,waterLevel));
          float grazing=pow(1.-clamp(eye.z,0.,1.),5.);
          float haze=raining ? 2.4*smoothstep(1.,9.,pixel) : .15;
          vec3 reflection=textureLod(tDiffuse,projected.xy/projected.w+ripple*.065,haze).rgb;
          vec3 scatter=raining ? vec3(.02,.027,.033) : vec3(.002,.003,.0035);
          if (raining) scatter+=vec3(.09)*length(ripple);
          for(int i=0;i<2;i++) {
            vec3 delta=sources[i].xyz-vec3(p,waterLevel);
            float d=max(length(delta),1.);
            float flux=sources[i].w*max(delta.z,0.)/(d*d*d);
            scatter+=vec3(.008,.011,.011)*min(2.,flux*.45);
          }
          gl_FragColor=vec4(reflection*(.024+.79*grazing)+scatter,1.);
          ${output}
        }
      `,
    },
  })
  Object.assign((mirror.material as T.ShaderMaterial).uniforms, {
    seconds,
    sources: { value: sources },
    arrival: { value: arrival },
    waterLevel: { value: level },
    impact: { value: new T.Vector2(...(ball?.centre.slice(0, 2) ?? [])) },
    raining: { value: !!rain },
    dry: {
      value: rain
        ? new T.Vector4(...rain.shelter.min.slice(0, 2), ...rain.shelter.max.slice(0, 2))
        : new T.Vector4(),
    },
  })
  mirror.frustumCulled = false
  const material = mirror.material as T.ShaderMaterial
  material.colorWrite = material.depthWrite = boxes.length > 0
  const target = mirror.getRenderTarget()
  target.texture.generateMipmaps = true
  target.texture.minFilter = T.LinearMipmapLinearFilter
  mirror.position.z = level
  return mirror
}

export function movingWater(seconds: Clock, sea: boolean) {
  return new T.ShaderMaterial({
    uniforms: { seconds, sea: { value: sea } },
    transparent: !sea,
    depthWrite: sea,
    vertexShader,
    fragmentShader:
      noise +
      `
      varying vec3 place;
      uniform float seconds;
      uniform bool sea;
      void main() {
        if (sea) {
          float wave = clouds(place.xy/260.+seconds*.08) + .4*clouds(place.xy/70.-seconds*.15);
          vec3 seaColor = vec3(.13,.15,.19)*(.84+.21*wave);
          gl_FragColor = vec4(mix(seaColor,vec3(.29,.32,.38),smoothstep(22000.,116000.,distance(place,cameraPosition))),1.);
        } else {
          float flow = clouds(vec2((place.x+place.y)/5.,(place.z+seconds*420.)/90.));
          gl_FragColor = vec4(vec3(.55,.65,.72)*flow,.13+.58*flow);
        }
        ${output}
      }
    `,
  })
}
