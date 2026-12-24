varying vec3 pointOnFace, axisNormal;
varying vec4 faceLimits;
vec3 origin,face;
uniform highp sampler2D boxes;
uniform vec4 ball;
#if EMITTERS > 0
uniform bool bounce, shadedSkylight, shadedWindow;
uniform float bounceRange;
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

vec4 illuminate(float phase, int samples, bool windowBeam) {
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
    for (int i=0; i<samples; ++i) {
      // Stratify the long dimension so a narrow opening survives at a distance.
      vec2 uv=vec2(fract(float(i)*.618034+phase),(float(i)+phase)/float(samples))-.5;
      vec3 ray=delta+u*uv.x+v*uv.y;
      float w=max(0.,dot(face,ray))/pow(max(1.,dot(ray,ray)),2.);
      total+=w;
      if(!windowBeam && i%4==0) ray+=inset*side*.94;
      if(w>0. && trace(ray,1.,true)==1.) lit+=w;
    }
    visibility[j]=total>0.?lit/total:0.;
    // At grazing incidence more of the window's light is diffuse.
    visibility[j]*=1.-.49*side;
    float projected=pendant ? length(delta) : abs(dot(delta,cross(u,v)));
    energy+=lit*projected*radiance[j]/(float(samples)*3.141593);
  }
  return vec4(visibility,sqrt(min(1.,energy/energyRange)),1.);
}

// Recessed openings leave very few visible samples near the beam edge.
// Filter in square-root space so the bright centre doesn't wash out
// that edge. Stay within this face even at the wall/ceiling junction.
vec2 windowVisibility(vec2 centre) {
  // Symmetric binomial weights, summing to 64 along each axis.
  const float wide[4]=float[4](20.,15.,6.,1.);
  const float narrow[4]=float[4](24.,16.,4.,0.);
  int radius=shadedWindow ? 2 : 3;
  vec2 filtered=vec2(0.);
  for(int i=-radius;i<=radius;i++) for(int j=-radius;j<=radius;j++) {
    vec2 q=clamp(gl_FragCoord.xy+vec2(i,j),faceLimits.xy,faceLimits.zw);
    float weight=shadedWindow ? narrow[abs(i)]*narrow[abs(j)] : wide[abs(i)]*wide[abs(j)];
    vec4 tap=texelFetch(directMap,ivec2(q),0);
    // Texels buried in columns carry no lighting. Extend the visible face
    // across them to avoid a dark rim where the beam meets a column.
    filtered+=weight/4096.*sqrt(shadedWindow && tap.a==0. ? centre : tap.rg);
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
  bool onBoundary=abs(dot(origin-boundary,axisNormal)-.5)<.1;
  if (onBoundary) {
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
  bool skylitFloor=shadedSkylight && onBoundary && axisNormal.z>.5;
  bool windowBeam=shadedWindow && onBoundary;
  if (!bounce) {
    // Sample the same points on the skylight across the floor so neighbouring
    // texels agree on the column's silhouette. Finer strata keep the soft
    // edge from stepping as more of the opening comes into view.
    int rays=skylitFloor ? 144 : windowBeam ? 96 : 48;
    gl_FragColor=illuminate(skylitFloor || windowBeam ? .5 : phase, rays, windowBeam);
    return;
  }
  visibility=texelFetch(directMap,ivec2(gl_FragCoord.xy),0).rg;
  // Columns split the skylight into narrow slivers on perimeter walls.
  // Filter those shadows without softening the floor or the columns.
  bool skylitWall=shadedSkylight && onBoundary && axisNormal.z==0.;
  bvec2 window=bvec2(false);
  if(onBoundary && axisNormal.z<-.5 && !shadedWindow) {
    for(int j=0;j<EMITTERS;j++) {
      vec2 p=centres[j].xy;
      window[j]=any(notEqual(p,clamp(p,roomMin.xy,roomMax.xy)));
    }
  }
  if(skylitWall) visibility=windowVisibility(visibility)*.94;
  else if(any(window)) visibility=mix(visibility,windowVisibility(visibility),window);
  // A single tall window projects the same narrow beam across the floor,
  // ceiling and far wall. Preserve slivers seen obliquely through the
  // recess while compressing highlights immediately under the opening.
  vec2 toWindow=centres[0].xy-origin.xy;
  float distanceToWindow=length(toWindow)/length(roomMax.xy-roomMin.xy);
  vec2 inset=centres[0].xy-clamp(centres[0].xy,roomMin.xy,roomMax.xy);
  vec2 outward=inset/max(1.,length(inset));
  float facing=dot(face.xy,outward);
  float depth=dot(toWindow-inset,outward);
  if(windowBeam) {
    float grazing=1.-smoothstep(.48,.60,abs(dot(normalize(toWindow),outward)));
    float gain=axisNormal.z==0. ? 1. : mix(.34,1.25,smoothstep(.03,.46,distanceToWindow));
    if(axisNormal.z>.5) gain*=.52;
    // At the adjacent wall the grazing boost otherwise concentrates the
    // light into a bright band just beyond the shadow of the window jamb.
    if(axisNormal.z==0. && abs(facing)<.01)
      gain*=mix(.43,1.,smoothstep(300.,750.,depth));
    visibility=windowVisibility(visibility)*gain*(1.+6.*grazing);
  } else if(shadedWindow && depth<0. && abs(facing)<.01) {
    // The full panel is visible inside the reveal, even where the last
    // lightmap sample falls behind the emitter. Soften its direct glare.
    float across=abs(dot(toWindow,abs(outward.yx)));
    if(across<length(horizontal[0])*.5 && abs(origin.z-centres[0].z)<length(vertical[0])*.5)
      visibility.x=.10;
  }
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
  int samples=any(window) || windowBeam ? 96 : 32;
  // A few rays hitting bright concrete under the skylight can dominate
  // the bounce on an otherwise dim wall. Limit each ray before averaging.
  float bounceLimit=skylitWall ? .35 : shadedWindow ? 2. : energyRange;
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
    openness.y+=min(reflected(origin+d*ray),bounceLimit);
#else
    openness.x+=d/(d+95.);
    openness.y+=smoothstep(0.,1400.,d)*max(0.,ray.z);
#endif
  }
  openness/=float(samples);
#if EMITTERS > 0
  // Approximate light from further bounces where a column screens the
  // main skylight. Keep the directly lit floor at its original exposure.
  if(skylitFloor)
    openness.y+=.21*(1.-visibility.x);
  if(shadedWindow) {
    // The columns screen the far end from diffuse light. Most of the
    // returning light falls on the wall around the opening and the floor.
    float farEnd=smoothstep(.34,.80,distanceToWindow);
    float spill=1.-smoothstep(0.,.48,distanceToWindow);
    openness*=1.-vec2(1.,.6)*farEnd;
    openness.y+=.35*spill*spill;
    if(onBoundary && axisNormal.z>.5)
      openness.y+=.38*(1.-smoothstep(.25,.8,distanceToWindow));
    if(onBoundary && face.z==0. && facing<.99) {
      float edge=min(roomMax.z-origin.z,origin.z-roomMin.z);
      // Fade the returning light into the same shadow on both sides
      // of the junction. The reveal also lights the shaded side wall.
      vec2 ends=min(origin.xy-roomMin.xy,roomMax.xy-origin.xy);
      float along=dot(ends,abs(outward.yx));
      float corner=along+depth;
      float bounceLight=facing<-.99
        ? 2.4*(1.-exp(-along/330.))
        : 2.8*(1.-exp(-depth/25.))*exp(-depth/115.);
      openness.y+=(bounceLight*smoothstep(0.,120.,edge)-.25*exp(-corner/24.))*spill*spill;
    }
    openness.y/=bounceRange;
  }
  // The final row measures light entering the stairs. Keep direct energy
  // alongside the bounce instead of ambient occlusion for these samples.
  if(int(gl_FragCoord.y)==textureSize(directMap,0).y-1) {
    float direct=texelFetch(directMap,ivec2(gl_FragCoord.xy),0).b;
    openness.x=min(1.,energyRange*direct*direct);
  }
#endif
  gl_FragColor=vec4(visibility,openness);
}
