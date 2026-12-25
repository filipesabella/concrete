// Mirror images in the puddles. The scene's alpha is 1 where it is dry.
varying vec2 coord;
uniform sampler2D pixels, depths;
uniform mat4 inverseProjection, cameraWorld, reflectionMatrix, terraceMatrix;
uniform sampler2D reflection, terrace;
uniform float level, poolLevel, terraceLevel, seconds;
uniform bool raining;
uniform vec4 shelter;
vec3 positionAt(vec2 uv) {
  float depth = texture2D(depths,uv).r;
  vec4 p = inverseProjection * vec4(vec3(uv,depth)*2.-1.,1.);
  return p.xyz / p.w;
}
void main() {
  vec4 scene=textureLod(pixels,coord,0.);
  vec3 world=(cameraWorld*vec4(positionAt(coord),1.)).xyz, eye=cameraWorld[3].xyz;
  bool raised=terraceLevel>level && abs(world.z-terraceLevel)<4.;
  float plane=raised ? terraceLevel : level;
  vec2 footprint=fwidth(world.xy);
  if(scene.a<.999 && abs(world.z-plane)<4. && eye.z>plane) {
    vec3 ray=normalize(world-eye), n=vec3(0.,0.,1.);
    bool covered=!raised && all(greaterThan(world.xy,shelter.xy)) && all(lessThan(world.xy,shelter.zw));
    if(raining && !covered)
      n=normalize(vec3(rings(world.yx,seconds,max(footprint.x,footprint.y)).yx*.3,1.));
    float fresnel=.04+.96*pow(1.-clamp(-dot(ray,n),0.,1.),5.);
    // Follow the tilted ray a few metres to see how far the image moves.
    vec3 bounced=reflect(ray,n);
    vec3 seen=vec3(world.xy,0.)+bounced*vec3(1.,1.,sign(bounced.z))*(n.z<1. ? 500. : 0.);
    seen.z+=raised ? 0. : level-poolLevel;
    // Stay clear of the image's lower edge, where walls meet the mirror.
    seen.z+=.003*distance(world,eye);
    vec4 q=(raised ? terraceMatrix : reflectionMatrix)*vec4(seen,1.);
    vec2 uv=q.xy/q.w;
    vec3 mirrored=raised ? textureLod(terrace,uv,.5).rgb : textureLod(reflection,uv,.5).rgb;
    scene.rgb=mix(scene.rgb,mirrored,(1.-scene.a)*fresnel);
  }
  // The bloom would spread a single invalid pixel over the whole screen.
  if(any(isnan(scene.rgb))) scene.rgb=vec3(0.);
  gl_FragColor=vec4(min(scene.rgb,vec3(6e4)),1.);
}
