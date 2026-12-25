// The last step of the camera: local exposure, bloom and film.
varying vec2 coord;
uniform sampler2D pixels, bright, glow, wide, wider;
uniform float aspect;

// A 3×3 Gaussian on one mip level.
vec3 blurred(float lod) {
  vec2 texel=1./vec2(textureSize(bright,int(lod)));
  vec3 sum=vec3(0.);
  for(int i=-1;i<=1;i++) for(int j=-1;j<=1;j++) {
    vec2 weight=vec2(2-abs(i),2-abs(j))*.25;
    sum+=textureLod(bright,coord+vec2(i,j)*texel,lod).rgb*weight.x*weight.y;
  }
  return sum;
}
void main() {
  vec3 color=textureLod(pixels,coord,0.).rgb;

  vec3 bloom=.03898*blurred(0.)+.01553*blurred(1.)+.01323*blurred(2.)
    +.00743*(textureLod(glow,coord,0.).rgb+textureLod(wide,coord,0.).rgb)
    +.00686*textureLod(wider,coord,0.).rgb;

  vec2 corner=(coord*2.-1.)*vec2(1.,aspect)*sqrt(2./(1.+aspect*aspect))*.4;
  float vignette=1./(1.+dot(corner,corner));
  color=(color*localExposure(color,coord)+bloom)*vignette*vignette*exp2(opening())/scale;
  color=film(color);
  color=mix(color*12.92,1.055*pow(color,vec3(1./2.4))-.055,vec3(greaterThan(color,vec3(.0031308))));
  // Hide the steps between 8-bit levels in the dark gradients.
  float dither=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
  gl_FragColor=vec4(color+(dither-.5)/255.,1.);
}
