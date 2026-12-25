// Local exposure keeps detail and moves large areas towards middle grey.
// The brightness around each pixel is stored as a logarithm in alpha.
uniform sampler2D small, soft, meter;
uniform float scale, bias;

float unpackMeter(vec4 c) { return dot(c.rgb,vec3(1.,1./255.,1./65025.))*30.-10.; }
float logAt(sampler2D map,vec2 uv) { return textureLod(map,uv,0.).a*30.-10.; }

// How far to open the lens for the whole image, in stops.
float opening() { return log2(.18)+bias-unpackMeter(texture2D(meter,vec2(.5))); }

float localExposure(vec3 color,vec2 uv) {
  // The average around each pixel leaves out areas of a different brightness.
  float own=clamp(log2(max(dot(color,vec3(1./3.))/scale,1e-6)),-10.,20.);
  vec2 texel=1./vec2(textureSize(small,0));
  vec2 near=vec2(own,1.)*.25;
  for(int i=-2;i<=2;i++) for(int j=-2;j<=2;j++) {
    float light=logAt(small,uv+vec2(i,j)*texel*1.3);
    float weight=max(0.,1.-abs(light-own)/1.4)*exp(-.22*float(i*i+j*j));
    near+=vec2(light,1.)*weight;
  }
  float base=mix(near.x/near.y,logAt(soft,uv),.6)-unpackMeter(texture2D(meter,vec2(.5)));
  return exp2(base*(base>0. ? .75-1. : .7-1.));
}
