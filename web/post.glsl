varying vec2 coord;
varying float balance;
uniform float windowMeter;
uniform sampler2D pixels, depths;
uniform mat4 inverseProjection, cameraWorld, reflectionMatrix;
uniform sampler2D reflection;
uniform float level, poolLevel;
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
  if(scene.a<.999 && abs(world.z-level)<4. && cameraWorld[3].z>level) {
    vec4 reflected=reflectionMatrix*vec4(world.xy,level-poolLevel,1.);
    vec2 uv=reflected.xy/reflected.w;
    float facing=clamp((cameraWorld[3].z-level)/length(p),0.,1.);
    float fresnel=.035+.71*pow(1.-facing,5.);
    float fade=smoothstep(0.,.04,min(min(uv.x,uv.y),min(1.-uv.x,1.-uv.y)));
    color=mix(color,textureLod(reflection,uv,.7).rgb,(1.-scene.a)*fresnel*fade);
  }
  float lod=max(1.,log2(1./(stepSize.y*130.)));
  vec3 glow=bloom(lod,stepSize)*.42+bloom(lod+1.6,stepSize)*.29+bloom(lod+3.,stepSize)*.18
           +bloom(lod+4.8,stepSize)*.11;
  color+=glow*mix(.065,.02,windowMeter);
  color*=1.-.55*dot(coord-.5,coord-.5);
  gl_FragColor = vec4(color*balance,1.);
  #include <tonemapping_fragment>
  #include <colorspace_fragment>
}
