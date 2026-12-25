// The cloud cover of unreal/Art/shaders/sky.hlsl and the height fog of
// Raise.cpp. Unreal's X points north (our Y).
uniform vec4 air;      // luminance, dawn, fog density, fog height
uniform vec3 airSun;
const float airFalloff=2e-5, domeRadius=400000.;

vec3 clouded(vec3 ray,float seconds) {
  float up=max(ray.z,0.);
  vec2 p=ray.yx/(up+.18)+seconds*.004;
  float bank=field(p*1.3,1), wisp=field(ray.yx/(up+.18)*4.+seconds*.0068,9);
  if(air.y>.5) {
    float facing=clamp(dot(normalize(ray.xy+1e-5),normalize(airSun.xy))*.5+.5,0.,1.);
    vec3 night=vec3(.3,.38,.52)*mix(1.,.7,up)*mix(.8,1.15,bank);
    vec3 glow=mix(vec3(.5,.42,.44),vec3(2.6,1.35,.62),facing*facing*facing);
    float lit=smoothstep(.35,.8,bank)*exp(-1.8*up)*facing*facing;
    return (mix(night,glow,exp(-5.*up))+vec3(1.1,.5,.3)*lit)*air.x;
  }
  float cover=mix(1.,mix(.62,1.3,bank)*mix(.86,1.14,wisp),smoothstep(0.,.16,up));
  return vec3(.93,.98,1.06)*mix(.62,1.25,pow(up,.7))*cover*air.x;
}

// How much light survives the fog along a ray of the given length.
float clarity(float height,float climb,float reach) {
  float density=air.z*exp2(-airFalloff*(height-air.w));
  float fall=max(-127.,airFalloff*climb*reach);
  float mean=abs(fall)>.001 ? (1.-exp2(-fall))/fall : .693147-.240227*fall;
  return exp2(-density*mean*reach);
}
vec3 fogged(vec3 color,vec3 from,vec3 to) {
  if(air.x==0.) return color;
  vec3 path=to-from;
  float reach=length(path);
  vec3 haze=(air.y>.5 ? vec3(.75,.6,.55) : vec3(.58,.61,.66))*air.x;
  return mix(haze,color,clarity(from.z,path.z/max(reach,.01),reach));
}
vec3 skyAt(vec3 from,vec3 ray,float seconds) {
  return fogged(clouded(ray,seconds),from,from+ray*domeRadius);
}
