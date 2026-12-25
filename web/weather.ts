import * as T from 'three'
import { Reflector } from 'three/addons/objects/Reflector.js'
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js'
import { litSurface, type Lit, type Scans } from './materials.ts'
import { middle, size, skyDirection, sunlight, vec, type Atmosphere } from './units.ts'
import { finish, type Ball, type Block, type Box, type Rain, type Sky } from './world.ts'
import noise from './noise.glsl'
import air from './sky.glsl'
import surface from './sphere.glsl'

export type Clock = { value: number }
const vertexShader = `
  varying vec3 place;
  void main() {
    place = (modelMatrix * vec4(position,1.)).xyz;
    gl_Position = projectionMatrix * viewMatrix * vec4(place,1.);
  }
`

export function openAir(
  scene: T.Scene,
  sky: Sky,
  solid: Block[],
  bounds: Box,
  seconds: Clock,
  { atmosphere, scale }: Lit
) {
  const centre = middle(bounds)
  const sun = skyDirection(sky.sun)
  const dome = new T.Mesh(
    new T.SphereGeometry(195000, 48, 24),
    new T.ShaderMaterial({
      side: T.BackSide,
      depthWrite: false,
      uniforms: { seconds, ...atmosphere },
      vertexShader,
      fragmentShader:
        noise +
        air +
        `
      varying vec3 place;
      uniform float seconds;
      void main() {
        gl_FragColor = vec4(skyAt(cameraPosition,normalize(place-cameraPosition),seconds),1.);
      }
    `,
    })
  )
  dome.position.copy(centre)
  scene.add(dome)
  if (sky.dawn) {
    const light = new T.DirectionalLight(new T.Color(...sunlight(sky, scale).toArray()), 1)
    const across = new T.Vector3(0, 0, 1).cross(sun).normalize()
    const upward = sun.clone().cross(across)
    // How far a box reaches from the centre of the room, both ways.
    const reach = (b: Box, way: T.Vector3) => {
      const along = middle(b).sub(centre).dot(way)
      const half = size(b).dot(new T.Vector3(...way.toArray().map(Math.abs))) / 2 + 20
      return [along - half, along + half]
    }
    // Distant towers shade the room too when the sun is this low.
    const depths = solid.filter((b) => b.finish !== finish.water).flatMap((b) => reach(b, sun))
    const [left, right] = reach(bounds, across)
    const [bottom, top] = reach(bounds, upward)
    const far = Math.max(...depths)
    light.position.copy(centre).addScaledVector(sun, far)
    light.target.position.copy(centre)
    light.castShadow = true
    light.shadow.mapSize.set(2048, 2048)
    // Texels in line with the walls keep the edges of their shadows straight.
    light.shadow.camera.up.set(0, 0, 1)
    Object.assign(light.shadow.camera, { left, right, top, bottom, near: 0, far: far - Math.min(...depths) })
    light.shadow.camera.updateProjectionMatrix()
    light.shadow.normalBias = 1.8
    scene.add(light, light.target)
  }
  if (sky.rain) scene.add(rainfall(sky.rain, seconds, atmosphere))
}

// The drizzle of unreal/Art/shaders/rain.hlsl: cylinders around the camera, each
// with drops falling down it. The depth test hides those behind walls.
function rainfall(rain: Rain, seconds: Clock, { air }: Atmosphere) {
  const layers = Array.from({ length: 8 }, (_, layer) => {
    const radius = 140 * 1.6 ** layer
    const shell = new T.CylinderGeometry(radius, radius, radius * 80, 96, 40, true)
    shell.rotateX(Math.PI / 2)
    const { count } = shell.attributes.position
    return shell.setAttribute(
      'layer',
      new T.Float32BufferAttribute(new Float32Array(count).fill(layer), 1)
    )
  })
  const pixelAngle = { value: 0 }
  const shells = new T.Mesh(
    mergeGeometries(layers),
    new T.ShaderMaterial({
      transparent: true,
      depthWrite: false,
      side: T.BackSide,
      uniforms: {
        seconds,
        air,
        pixelAngle,
        low: { value: vec(rain.min) },
        high: { value: vec(rain.max) },
        dryMin: { value: vec(rain.shelter.min) },
        dryMax: { value: vec(rain.shelter.max) },
        walls: { value: new T.Vector4().fromArray(rain.walls) },
      },
      vertexShader: `
        attribute float layer;
        varying vec3 ray;
        flat varying int ring;
        void main() {
          ray=position;
          ring=int(layer);
          gl_Position=projectionMatrix*viewMatrix*vec4(cameraPosition+position,1.);
        }
      `,
      fragmentShader:
        noise +
        `
        varying vec3 ray;
        flat varying int ring;
        uniform float seconds, pixelAngle;
        uniform vec3 low, high, dryMin, dryMax;
        uniform vec4 walls, air;
        void main() {
          float radius=140.*pow(1.6,float(ring));
          vec3 way=normalize(ray);
          float away=radius/max(length(way.xy),.02);
          vec3 at=cameraPosition+way*away;
          vec2 safe=way.xy+step(abs(way.xy),vec2(1e-5))*2e-5;
          vec2 one=(low.xy-cameraPosition.xy)/safe, other=(high.xy-cameraPosition.xy)/safe;
          vec2 first=min(one,other), then=max(one,other);
          float enter=max(0.,max(first.x,first.y)), leave=min(then.x,then.y);
          // Beyond the room, it shows only where the ray passes over the wall.
          float top=then.x<then.y ? (way.x>0. ? walls.y : walls.w) : (way.y>0. ? walls.x : walls.z);
          bool over=cameraPosition.z+way.z*leave>top;
          bool dry=all(greaterThan(at.xy,dryMin.xy)) && all(lessThan(at,dryMax));
          if(leave<=enter || away<enter || (away>leave && !over) || dry) discard;

          // Unreal's X points north.
          float turn=atan(way.x,way.y)/6.2831853+.5;
          float columns=floor(6.2831853*radius/(6.+radius*.008)+.5);
          float width=6.2831853*radius/columns, column=floor(turn*columns);
          float pace=grain(vec2(column,float(ring)),1);
          float down=(at.z+seconds*mix(200.,280.,pace))/105.+pace*17.;
          vec2 drop=vec2(column,floor(down));
          float side=(grain(drop,100+ring)-.5)*.8, size=grain(drop,200+ring);
          if(size>.65) discard;
          // Thinner than a pixel, a drop covers only part of it.
          float thick=mix(.04,.09,size), shown=max(thick,away*pixelAngle*1.3);
          float off=abs(fract(turn*columns)-.5-side)*width;
          float across=clamp(1.5-off/(shown*.5),0.,1.)*thick/shown;
          float along=smoothstep(0.,.5,1.-abs(fract(down)-.5)/mix(.04,.08,size));
          gl_FragColor=vec4(vec3(.93,.98,1.06)*air.x,across*along*.34);
        }
      `,
    })
  )
  shells.frustumCulled = false
  shells.layers.set(1)
  shells.onBeforeRender = (renderer, _scene, camera) => {
    const { height } = renderer.getRenderTarget() ?? renderer.domElement
    pixelAngle.value = 2 / (camera.projectionMatrix.elements[5] * height)
  }
  return shells
}

// How much water mirrors, by the cosine of the view angle and its roughness.
// This is the fit that Unreal uses, for a reflectance of four percent.
const gloss = `
  float gloss(float facing,float rough) {
    vec4 r=rough*vec4(-1.,-.0275,-.572,.022)+vec4(1.,.0425,1.04,-.04);
    float a=min(r.x*r.x,exp2(-9.28*facing))*r.x+r.y;
    return .04*(r.z-1.04*a)+1.04*a+r.w;
  }
`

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
  lit: Lit,
  sky?: Sky
) {
  const [x, y, z] = ball.centre
  const material = new T.MeshStandardMaterial()
  material.onBeforeCompile = (shader) => {
    const shelter = sky?.rain?.shelter
    Object.assign(shader.uniforms, {
      seconds,
      radius: { value: ball.radius },
      dripping: { value: !!ball.dripping },
      raining: { value: !!sky?.rain },
      dryMin: { value: vec(shelter?.min ?? [0, 0, 0]).sub(vec(ball.centre)) },
      dryMax: { value: vec(shelter?.max ?? [0, 0, 0]).sub(vec(ball.centre)) },
      landing: { value: ball.dripping ? flight(ball.dripping.from - z - ball.radius) : 0 },
      scan: { value: scans.Floor_Color },
      surfaceMap: { value: scans.Floor_Surface },
      bumpScan: { value: scans.Floor_Normal },
    })
    litSurface(shader, lit, 0, undefined, surface, true)
    shader.vertexShader =
      'varying vec3 local;\n' +
      shader.vertexShader.replace(
        '#include <begin_vertex>',
        '#include <begin_vertex>\nlocal = position;'
      )
    shader.fragmentShader =
      `
      varying vec3 local;
      uniform sampler2D scan,surfaceMap,bumpScan;
      uniform bool dripping, raining;
      uniform vec3 dryMin,dryMax;
      uniform float seconds,radius,landing;
    ` + shader.fragmentShader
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
      new T.MeshBasicMaterial({ color: new T.Color(0.35, 0.42, 0.45) })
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
  boxes: Block[],
  floor: number,
  seconds: Clock,
  { light, atmosphere }: Lit,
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
          const plane = new T.PlaneGeometry(x, y).translate(c.x, c.y, 0)
          const [left, low, width, height] = light.rectOf(b, 5)
          const uv = plane.attributes.uv as T.BufferAttribute
          for (let i = 0; i < uv.count; i++)
            uv.setXY(i, left + uv.getX(i) * width, low + uv.getY(i) * height)
          return plane
        })
      )
  const arrival = ball?.dripping ? delay(ball) + flight(ball.centre[2] - ball.radius - level) : 0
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
        varying vec2 p, atlas;
        void main(){
          p = position.xy;
          atlas = uv;
          gl_Position = projectionMatrix * modelViewMatrix * vec4(position,1.);
        }
      `,
      fragmentShader:
        noise +
        air +
        gloss +
        `
        varying vec2 p, atlas;
        uniform mat4 textureMatrix;
        uniform sampler2D tDiffuse, totalAtlas, bounceAtlas;
        uniform float seconds, arrival, waterLevel;
        uniform vec2 impact;
        uniform bool raining;
        uniform vec4 dry;
        void main(){
          float pixel=max(fwidth(p.x),fwidth(p.y));
          vec2 tilt=slopeAt(p/120.+seconds*vec2(.05,.08),4)*.006
                   +slopeAt(p/34.+seconds*vec2(-.12,.07),5)*.004*clamp(1.5-pixel/17.,0.,1.);
          bool open=raining && !(all(greaterThan(p,dry.xy)) && all(lessThan(p,dry.zw)));
          if(open) tilt+=rings(p.yx,seconds,pixel).yx*.3;
          if(arrival > 0.) {
            float away=max(.01,length(p-impact));
            for (int i=0;i<4;i++) {
              float t=dropAge(seconds-arrival,i);
              if(t<=0.) continue;
              float d=away-t*34.;
              tilt += (p-impact)/away*sin(d*.62)*exp(-d*d*.008/(1.+t)-t*.85)*.16
                      *clamp(t*8.,0.,1.)/sqrt(1.+away/25.)*clamp(1.6-pixel/5.,0.,1.);
            }
          }
          vec3 at=vec3(p,waterLevel), ray=normalize(at-cameraPosition);
          vec3 n=normalize(vec3(tilt,1.));
          vec3 bounced=reflect(ray,n);
          bounced.z=abs(bounced.z);
          // Follow the tilted ray a few metres to see how far the image moves.
          vec4 q=textureMatrix*vec4(vec3(p,0.)+bounced*500.,1.);
          float rough=.02+(open ? .1*clamp(pixel/4.-.6,0.,1.) : 0.);
          vec3 mirrored=textureLod(tDiffuse,q.xy/q.w,rough*25.).rgb;
          float fresnel=gloss(clamp(-dot(ray,n),0.,1.),rough);
          vec2 full=vec2(textureSize(totalAtlas,0));
          vec3 lux=textureLod(totalAtlas,atlas/full,0.).rgb+textureLod(bounceAtlas,atlas/full,0.).rgb;
          vec3 color=mirrored*fresnel+vec3(.008,.011,.011)*lux/3.14159265;
          gl_FragColor=vec4(fogged(color,cameraPosition,at),1.);
        }
      `,
    },
  })
  Object.assign((mirror.material as T.ShaderMaterial).uniforms, {
    seconds,
    ...atmosphere,
    totalAtlas: light.uniforms.totalAtlas,
    bounceAtlas: light.uniforms.bounceAtlas,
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

export function movingWater(seconds: Clock, sea: boolean, { atmosphere }: Lit, towers: Box[]) {
  return new T.ShaderMaterial({
    defines: { TOWERS: towers.length },
    uniforms: {
      seconds,
      ...atmosphere,
      sea: { value: sea },
      footprints: {
        value: towers.map((tower) => {
          const c = middle(tower)
          const extent = size(tower)
          return new T.Vector4(c.x, c.y, extent.x / 2, extent.y / 2)
        }),
      },
      heights: { value: towers.map((tower) => tower.max[2]) },
    },
    transparent: !sea,
    depthWrite: sea,
    vertexShader,
    fragmentShader:
      noise +
      air +
      gloss +
      `
      varying vec3 place;
      uniform float seconds;
      uniform bool sea;
      #if TOWERS > 0
      uniform vec4 footprints[TOWERS];
      uniform float heights[TOWERS];
      #endif
      // The sky and the towers around the room are all there is to reflect.
      vec3 mirrored(vec3 ray) {
        vec3 color=skyAt(place,ray,seconds);
        #if TOWERS > 0
        float nearest=1e7;
        for(int i=0;i<TOWERS;++i) {
          vec2 inverse=1./(ray.xy+vec2(1e-6)), off=footprints[i].xy-place.xy;
          vec2 a=(off-footprints[i].zw)*inverse, b=(off+footprints[i].zw)*inverse;
          float enter=max(max(min(a.x,b.x),min(a.y,b.y)),0.), leave=min(max(a.x,b.x),max(a.y,b.y));
          if(enter<leave && enter<nearest && place.z+ray.z*enter<heights[i]) nearest=enter;
        }
        if(nearest<1e6) color=fogged(vec3(.13,.13,.12)*air.x,place,place+ray*nearest);
        #endif
        return color;
      }
      void main() {
        if (sea) {
          vec2 p=place.xy;
          float pixel=max(fwidth(p.x),fwidth(p.y));
          vec2 tilt=slopeAt(p/900.+seconds*vec2(.05,.03),1)*.05*clamp(1.5-pixel/450.,0.,1.)
            +slopeAt(p/260.+seconds*vec2(-.06,.11),2)*.06*clamp(1.5-pixel/130.,0.,1.)
            +slopeAt(p/70.+seconds*vec2(.16,.1),3)*.05*clamp(1.5-pixel/35.,0.,1.);
          vec3 n=normalize(vec3(tilt,1.)), ray=normalize(place-cameraPosition);
          float far=clamp(pixel/200.,0.,1.), fresnel=gloss(clamp(-dot(ray,n),0.,1.),mix(.1,.3,far));
          // The waves blur the image upwards. Average a few heights.
          float spread=mix(.06,.22,far);
          vec3 image=vec3(0.);
          for(int i=0;i<4;i++) {
            vec3 bounced=reflect(ray,normalize(n+vec3(-ray.xy,0.)*(float(i)-1.)*spread*.5));
            bounced.z=abs(bounced.z);
            image+=mirrored(normalize(bounced))*.25;
          }
          vec3 color=image*fresnel+vec3(.012,.016,.018)*air.x*.8;
          gl_FragColor=vec4(fogged(color,cameraPosition,place),1.);
        } else {
          float along=place.x+place.y, fall=place.z+seconds*420.;
          float sway=blobs(vec2(along/25.,fall/300.),1)*1.5;
          float fine=blobs(vec2(along/1.6+sway,fall/70.),2);
          float broad=blobs(vec2(along/11.+sway*.3,fall/210.),3);
          float foam=smoothstep(.35,.85,fine*.55+broad*.5);
          float light=air.x>0. ? air.x*.8 : .4;
          gl_FragColor=vec4(vec3(mix(.08,.7,foam))*light,mix(.12,.8,foam));
        }
      }
    `,
  })
}
