import * as T from 'three'
import film from './film.glsl'
import exposure from './exposure.glsl'
import develop from './eyes.glsl'

const vertexShader = `
  varying vec2 coord;
  void main() {
    coord = uv;
    gl_Position = vec4(position.xy,0.,1.);
  }
`

export function pass(fragmentShader: string, uniforms: Record<string, T.IUniform>) {
  return new T.Mesh(
    new T.PlaneGeometry(2, 2),
    new T.ShaderMaterial({
      uniforms,
      vertexShader,
      fragmentShader,
      depthTest: false,
      depthWrite: false,
    })
  )
}

const flat = new T.OrthographicCamera(-1, 1, 1, -1, 0, 1)
export function run(gl: T.WebGLRenderer, mesh: T.Mesh, target: T.WebGLRenderTarget | null) {
  gl.setRenderTarget(target)
  gl.render(mesh, flat)
}

// The automatic exposure of the Unreal camera, in Walker.cpp's settings: it
// meters between the 10th and 93rd percentile and adapts by 3 stops a second
// upwards and 1 downwards.
const metering = `
  uniform sampler2D pixels, previous;
  uniform float scale, dt;
  void main() {
    float bins[64];
    for(int i=0;i<64;i++) bins[i]=0.;
    float lod=max(0.,log2(float(textureSize(pixels,0).y)/54.)-1.), total=0.;
    for(int y=0;y<54;y++) for(int x=0;x<96;x++) {
      vec3 c=textureLod(pixels,(vec2(x,y)+.5)/vec2(96.,54.),lod).rgb;
      float light=dot(c,vec3(1./3.))/scale;
      if(light<=0.) continue;
      float place=clamp((log2(light)+10.)/30.,0.,1.)*62.999;
      int bin=int(place);
      bins[bin]+=1.-fract(place);
      bins[bin+1]+=fract(place);
      total+=1.;
    }
    float low=total*.1, high=total*.93;
    vec2 sum=vec2(0.);
    for(int i=0;i<64;i++) {
      float count=bins[i], outside=min(count,low);
      count-=outside;
      low-=outside;
      high-=outside;
      count=min(count,high);
      high-=count;
      sum+=vec2(float(i)/63.*30.-10.,1.)*count;
    }
    float goal=clamp(sum.x/max(sum.y,1e-4),log2(.18),log2(.18)+6.);
    vec3 packed=texture2D(previous,vec2(.5)).rgb;
    float from=dot(packed,vec3(1.,1./255.,1./65025.))*30.-10.;
    float speed=goal>from ? 3. : 1., gap=abs(goal-from);
    // Far from the goal the change is linear. The last 1.5 stops ease out.
    float linear=min(dt,max(0.,gap-1.5)/speed);
    gap=(gap-linear*speed)*exp2(-(dt-linear)*speed);
    float light=(goal+(goal>from ? -gap : gap)+10.)/30.;
    vec3 digits=fract(light*vec3(1.,255.,65025.));
    gl_FragColor=vec4(digits-digits.yzz*vec3(1./255.,1./255.,0.),1.);
  }
`
const shrinking = `
  varying vec2 coord;
  uniform sampler2D pixels;
  uniform float scale;
  void main() {
    vec2 texel=1./vec2(112.,63.);
    float lod=max(0.,log2(float(textureSize(pixels,0).y)*texel.y)-2.);
    vec4 sum=vec4(0.);
    for(int i=0;i<4;i++) for(int j=0;j<4;j++) {
      vec3 c=textureLod(pixels,coord+(vec2(i,j)-1.5)*.25*texel,lod).rgb;
      float light=max(dot(c,vec3(1./3.))/scale,1e-6);
      sum+=vec4(c,clamp((log2(light)+10.)/30.,0.,1.));
    }
    gl_FragColor=sum/16.;
  }
`
// Like Unreal's, the bloom starts from the locally exposed image at half size.
const brightening = `
  varying vec2 coord;
  uniform sampler2D pixels;
  void main() {
    vec3 color=textureLod(pixels,coord,0.).rgb;
    gl_FragColor=vec4(color*localExposure(color,coord),1.);
  }
`
const blurring = `
  varying vec2 coord;
  uniform sampler2D pixels;
  uniform vec2 along;
  uniform float sigma;
  void main() {
    vec2 texel=along/vec2(textureSize(pixels,0));
    vec4 sum=vec4(0.);
    float total=0.;
    int reach=int(ceil(sigma*2.5));
    for(int i=-reach;i<=reach;i++) {
      float weight=exp(-.5*float(i*i)/(sigma*sigma));
      sum+=textureLod(pixels,coord+float(i)*texel,0.)*weight;
      total+=weight;
    }
    gl_FragColor=sum/total;
  }
`

export function eyes(gl: T.WebGLRenderer, pixels: T.Texture, type: T.TextureDataType) {
  const buffer = (width: number, height: number, options: T.RenderTargetOptions = {}) =>
    new T.WebGLRenderTarget(width, height, { type, depthBuffer: false, ...options })
  const image = { value: pixels }
  const scale = { value: 1 }
  const bias = { value: 0 }
  const meter: T.IUniform<T.Texture | null> = { value: null }
  const small = buffer(112, 63)
  const bright = buffer(1, 1, {
    generateMipmaps: true,
    minFilter: T.LinearMipmapLinearFilter,
  })
  const dimmed = buffer(112, 63)
  const level = (width: number, height: number, sigma: number) => ({
    sigma,
    half: buffer(width, height),
    full: buffer(width, height),
  })
  const soft = level(112, 63, 4.6)
  // Each level blurs the one before. Together they give bloom sizes 4 to 6.
  const levels = [level(112, 63, 4.6), level(28, 16, 2.7), level(28, 16, 5.5)]
  const meters = [0, 1].map(() =>
    buffer(1, 1, {
      type: T.UnsignedByteType,
      minFilter: T.NearestFilter,
      magFilter: T.NearestFilter,
    })
  )
  const adapted = {
    pixels: image,
    scale,
    bias,
    meter,
    small: { value: small.texture },
    soft: { value: soft.full.texture },
  }
  const shrink = pass(shrinking, { pixels: { value: null }, scale })
  const blur = pass(blurring, {
    pixels: { value: null },
    along: { value: new T.Vector2() },
    sigma: { value: 1 },
  })
  const measure = pass(metering, {
    pixels: image,
    scale,
    previous: { value: null },
    dt: { value: 0 },
  })
  const brighten = pass(exposure + brightening, adapted)
  const print = pass(film + exposure + develop, {
    ...adapted,
    bright: { value: bright.texture },
    glow: { value: levels[0].full.texture },
    wide: { value: levels[1].full.texture },
    wider: { value: levels[2].full.texture },
    aspect: { value: 1 },
  })
  const reduce = (source: T.Texture, target: T.WebGLRenderTarget) => {
    shrink.material.uniforms.pixels.value = source
    run(gl, shrink, target)
  }
  const spread = (source: T.WebGLRenderTarget, { sigma, half, full }: ReturnType<typeof level>) => {
    const { uniforms } = blur.material
    uniforms.sigma.value = sigma
    uniforms.pixels.value = source.texture
    // The first sideways step reads the finer level at this level's texels.
    uniforms.along.value.set(source.width / half.width, 0)
    run(gl, blur, half)
    uniforms.pixels.value = half.texture
    uniforms.along.value.set(0, 1)
    run(gl, blur, full)
    return full
  }
  let turn = 0,
    opened = false
  return (luminanceScale: number, stops: number, aspect: number, dt: number) => {
    scale.value = luminanceScale
    bias.value = stops
    const next = meters[1 - turn]
    measure.material.uniforms.previous.value = meters[turn].texture
    measure.material.uniforms.dt.value = opened ? dt : 1000
    run(gl, measure, next)
    turn = 1 - turn
    opened = true
    meter.value = next.texture
    reduce(pixels, small)
    spread(small, soft)
    const { width, height } = pixels.image
    bright.setSize(Math.ceil(width / 2), Math.ceil(height / 2))
    run(gl, brighten, bright)
    reduce(bright.texture, dimmed)
    levels.reduce(spread, dimmed)
    print.material.uniforms.aspect.value = aspect
    run(gl, print, null)
  }
}
