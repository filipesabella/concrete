varying vec2 coord;
varying float balance;
uniform float windowMeter;
uniform sampler2D pixels, depths;
uniform mat4 inverseProjection, cameraWorld, reflectionMatrix;
uniform sampler2D reflection, terrace;
uniform float level, poolLevel, terraceLevel, seconds;
uniform bool raining;
uniform vec4 shelter;
vec3 bloom(float lod,vec2 span) {
  vec2 stepSize=exp2(lod)*span*.62;
  vec3 sum=vec3(0.);
  for(int i=-1;i<=1;i++) for(int j=-1;j<=1;j++){
    vec2 d=vec2(float(i),float(j));
    vec3 c=textureLod(pixels,coord+d*stepSize,lod).rgb;
    sum+=min(c,vec3(24.))*(1.-.28*dot(d,d));
  }
  return sum/5.64;
}
vec3 positionAt(vec2 uv) {
  float depth = texture2D(depths,uv).r;
  vec4 p = inverseProjection * vec4(vec3(uv,depth)*2.-1.,1.);
  return p.xyz / p.w;
}
void main() {
  vec3 p = positionAt(coord);
  vec2 stepSize = 1. / vec2(textureSize(depths,0));
  vec4 scene=textureLod(pixels,coord,0.);
  vec3 color=scene.rgb;
  vec3 world=(cameraWorld*vec4(p,1.)).xyz;
  bool raised=terraceLevel>level && abs(world.z-terraceLevel)<4.;
  float plane=raised ? terraceLevel : level;
  float height=cameraWorld[3].z-plane;
  vec2 footprint=fwidth(world.xy);
  if(scene.a<.999 && abs(world.z-plane)<4. && height>0.) {
    vec4 reflected=reflectionMatrix*vec4(world.xy,level-poolLevel,1.);
    // On the mirror plane itself the reflected camera reverses screen X.
    vec2 uv=raised ? vec2(1.-coord.x,coord.y) : reflected.xy/reflected.w;
    float facing=clamp(height/length(p),0.,1.);
    float fresnel=.035+.71*pow(1.-facing,5.);
    float fade=smoothstep(0.,.04,min(min(uv.x,uv.y),min(1.-uv.x,1.-uv.y)));
    bool covered=!raised && all(greaterThan(world.xy,shelter.xy)) && all(lessThan(world.xy,shelter.zw));
    if(raining && !covered) {
      vec2 ripple=rings(world.xy,seconds,max(footprint.x,footprint.y));
      vec3 tilt=vec3(ripple,0.);
      uv+=vec2(-dot(tilt,cameraWorld[0].xyz),dot(tilt,cameraWorld[1].xyz))*.085;
      fresnel=clamp(fresnel+.04+dot(tilt,normalize(world-cameraWorld[3].xyz))*.24,0.,1.);
    }
    vec3 mirrored=raised ? textureLod(terrace,uv,.7).rgb : textureLod(reflection,uv,.7).rgb;
    color=mix(color,mirrored,(1.-scene.a)*fresnel*fade);
  }
  float lod=max(1.,log2(1./(stepSize.y*130.)));
  vec3 glow=bloom(lod,stepSize)*.42+bloom(lod+1.6,stepSize)*.29+bloom(lod+3.,stepSize)*.18
           +bloom(lod+4.8,stepSize)*.11;
  // When the window fills the view, keep the bloom from washing out
  // the darker concrete around it as the exposure drops.
  color+=glow*mix(.065,.02*min(1.,balance*balance),windowMeter);
  color*=1.-.55*dot(coord-.5,coord-.5);
  gl_FragColor = vec4(color*balance,1.);
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
}
