varying vec3 pointOnFace, axisNormal;
varying vec4 faceLimits;
vec3 origin,face;
uniform highp sampler2D boxes;
uniform vec4 ball;
#if EMITTERS > 0
uniform bool bounce;
uniform vec3 roomMin, roomMax;
uniform highp sampler2D faceTable, directMap;
uniform float radiance[EMITTERS];
uniform vec3 centres[EMITTERS], horizontal[EMITTERS], vertical[EMITTERS];
// Square-root encoding keeps dim values precise without clipping the strip
// of floor immediately below a bright opening.
const float energyRange=24.;
#endif

int hit;
// Slab intersections, in units of the segment to the sample.
float trace(vec3 ray, float reach, bool anyHit) {
  hit=-1;
  vec3 inv = 1. / (ray + vec3(.00001));
  for (int i=0; i<textureSize(boxes,0).y; ++i) {
    vec3 a = (texelFetch(boxes,ivec2(0,i),0).xyz - origin)*inv;
    vec3 b = (texelFetch(boxes,ivec2(1,i),0).xyz - origin)*inv;
    vec3 lo=min(a,b), hi=max(a,b);
    float entry=max(max(lo.x,lo.y),lo.z);
    float leave=min(min(hi.x,hi.y),hi.z);
    if (entry>0. && entry<reach && entry<leave) {
      hit=i;
      reach=entry;
      if (anyHit) break;
    }
  }
  if (ball.w>0.) {
    vec3 d=ball.xyz-origin;
    float t=clamp(dot(d,ray)/dot(ray,ray),0.,reach);
    if (length(d-ray*t)<ball.w) { hit=-1; reach=t; }
  }
  return reach;
}

#if EMITTERS > 0
// Resolve the struck surface in the same atlas the room samples at run time.
float reflected(vec3 point) {
  if(hit<0) return 0.;
  vec4 a=texelFetch(boxes,ivec2(0,hit),0);
  if(a.w<0.) return 0.;
  vec3 b=texelFetch(boxes,ivec2(1,hit),0).xyz;
  vec3 uv=clamp((point-a.xyz)/max(b-a.xyz,vec3(.01)),0.,1.);
  vec3 edge=abs(uv-.5);
  int axis=edge.x>max(edge.z,edge.y) ? 0 : edge.y>edge.z ? 1 : 2;
  int side=axis*2+int(uv[axis]>.5);
  vec4 rect=texelFetch(faceTable,ivec2(side,int(a.w)),0);
  if(rect.x==0.) return 0.;
  vec2 st=rect.xy+rect.zw*(axis==0 ? uv.yz : axis==1 ? uv.xz : uv.xy);
  float energy=textureLod(directMap,st/vec2(textureSize(directMap,0)),0.).b;
  return energyRange*energy*energy;
}

vec4 illuminate(float phase) {
  vec2 visibility=vec2(1.);
  float energy=0.;
  for (int j=0; j<EMITTERS; ++j) {
    vec3 delta = centres[j]-origin;
    vec3 u=horizontal[j], v=vertical[j];
    // A pendant shines in all directions. Sample its 36 cm silhouette
    // perpendicular to the line of sight, using the point light's intensity.
    bool pendant=dot(u,u)==0.;
    if (pendant) {
      vec3 n=normalize(delta);
      u=normalize(cross(n,abs(n.x)<.8 ? vec3(1,0,0) : vec3(0,1,0)))*36.;
      v=cross(n,u);
    }
    // The light emits along local -Z. Cull receivers behind the panel.
    if (dot(delta,cross(u,v))<=0.) {
      visibility[j]=0.;
      continue;
    }
    if (dot(u,u)>dot(v,v)) {vec3 t=u; u=v; v=t;}
    // A recessed window emits mostly from the back, with a smaller diffuse
    // contribution from the lit sides of the opening. Keep the beam on the
    // ceiling and allow some spill onto the walls at grazing angles.
    vec3 inset=clamp(centres[j],roomMin,roomMax)-centres[j];
    float recess=length(inset.xy);
    float side=recess>0. && !pendant ? abs(dot(face.xy,vec2(-inset.y,inset.x)))/recess : 0.;
    float total=0., lit=0.;
    for (int i=0; i<48; ++i) {
      // Stratify the long dimension so a narrow opening survives at a distance.
      vec2 uv=vec2(fract(float(i)*.618034+phase),(float(i)+phase)/48.)-.5;
      vec3 ray=delta+u*uv.x+v*uv.y;
      float w=max(0.,dot(face,ray))/pow(max(1.,dot(ray,ray)),2.);
      total+=w;
      if(i%4==0) ray+=inset*side*.94;
      if(w>0. && trace(ray,1.,true)==1.) lit+=w;
    }
    visibility[j]=total>0.?lit/total:0.;
    // At grazing incidence more of the window's light is diffuse.
    visibility[j]*=1.-.49*side;
    float projected=pendant ? length(delta) : abs(dot(delta,cross(u,v)));
    energy+=lit*projected*radiance[j]/(48.*3.141593);
  }
  return vec4(visibility,sqrt(min(1.,energy/energyRange)),1.);
}

// Narrow windows leave very few visible samples near the beam edge.
// Filter in square-root space so the bright centre doesn't wash out
// that edge. Stay within this face even at the wall/ceiling junction.
vec2 windowVisibility() {
  // Symmetric binomial weights, summing to 64 along each axis.
  const float kernel[4]=float[4](20.,15.,6.,1.);
  vec2 filtered=vec2(0.);
  for(int i=-3;i<=3;i++) for(int j=-3;j<=3;j++) {
    vec2 q=clamp(gl_FragCoord.xy+vec2(i,j),faceLimits.xy,faceLimits.zw);
    float weight=kernel[abs(i)]*kernel[abs(j)]/4096.;
    filtered+=weight*sqrt(texelFetch(directMap,ivec2(q),0).rg);
  }
  return filtered*filtered;
}
#endif

void main() {
  origin=pointOnFace;
  face=axisNormal;
  if (dot(face,face)<.5) {
    float azimuth=origin.x*6.283185, polar=(1.-origin.y)*3.141593;
    face=vec3(-cos(azimuth)*sin(polar),cos(polar),sin(azimuth)*sin(polar));
    origin=ball.xyz+(ball.w+.5)*face;
  }
#if EMITTERS > 0
  // The floor, ceiling and walls overlap at the room boundary. Extend the
  // interior lighting through that overlap so filtering never pulls black
  // texels from behind the wall into the last visible strip.
  vec3 boundary=mix(roomMax,roomMin,greaterThan(axisNormal,vec3(0)));
  if (abs(dot(origin-boundary,axisNormal)-.5)<.1) {
    origin=clamp(origin,roomMin+.5,roomMax-.5);
  }
#endif
  // A cut face buried inside a neighbouring slab must not leak light
  // through the shared edge when multisampling.
  for(int i=0;i<textureSize(boxes,0).y;i++) {
    vec3 a=texelFetch(boxes,ivec2(0,i),0).xyz;
    vec3 b=texelFetch(boxes,ivec2(1,i),0).xyz;
    if(all(greaterThan(origin,a)) && all(lessThan(origin,b))) {
      gl_FragColor=vec4(0.);
      return;
    }
  }
  vec2 visibility=vec2(1.);
  float phase=fract(52.982 * fract(dot(gl_FragCoord.xy,vec2(.06711,.00584))));
#if EMITTERS > 0
  if (!bounce) {
    gl_FragColor=illuminate(phase);
    return;
  }
  visibility=texelFetch(directMap,ivec2(gl_FragCoord.xy),0).rg;
  // Only soften light from recessed wall openings on the room ceiling.
  // Keep the original shadow detail on the floor and around obstacles.
  bvec2 window=bvec2(false);
  if(axisNormal.z<-.5 && abs(origin.z-roomMax.z)<1.) {
    for(int j=0;j<EMITTERS;j++) {
      vec2 p=centres[j].xy;
      window[j]=any(notEqual(p,clamp(p,roomMin.xy,roomMax.xy)));
    }
  }
  if(any(window)) visibility=mix(visibility,windowVisibility(),window);
#endif
  // Cosine-weighted hemisphere, preserving both short contact and longer
  // distances. An overhang receives less sky than an exposed roof.
  vec3 tangent=abs(face.x)>.5 ? vec3(0,1,0) : vec3(1,0,0);
  vec3 bitangent=normalize(cross(face,tangent));
  tangent=cross(bitangent,face);
  vec2 openness=vec2(0.);
#if EMITTERS > 0
  float reach=length(roomMax-roomMin)+200.;
  // Reduce noise in the dim bounce just outside a window's beam.
  int samples=any(window) ? 96 : 32;
#else
  float reach=3000.;
  const int samples=20;
#endif
  for(int i=0;i<samples;i++) {
    float a=6.283185*(float(i)*.618034+phase);
    float r=(float(i)+.5)/float(samples);
    vec3 ray=face*sqrt(1.-r)+(cos(a)*tangent+sin(a)*bitangent)*sqrt(r);
    float d=trace(ray,reach,false);
#if EMITTERS > 0
    // Measure the fraction of the room visible to the diffuse fill. Use a
    // broad radius so a corner darkens gradually, even in a very tall room.
    openness.x+=smoothstep(0.,min(reach*.17,roomMax.z-roomMin.z),d);
    openness.y+=reflected(origin+d*ray);
#else
    openness.x+=d/(d+95.);
    openness.y+=smoothstep(0.,1400.,d)*max(0.,ray.z);
#endif
  }
  gl_FragColor=vec4(visibility,openness/float(samples));
}
