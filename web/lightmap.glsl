// Path-traced light in one atlas. Every side of every block owns a rectangle.
// DIRECT traces shadow rays towards the emitters, GATHER adds one bounce,
// and SMOOTH removes the noise without mixing neighbouring sides.
precision highp float;
precision highp int;
flat in int block;
flat in ivec2 facing;   // axis, positive side
in vec2 spot;
uniform highp sampler2D faceTable, nodes, emitters;
uniform vec4 ball, ballRect;
uniform int blockCount, nodeCount, emitterCount, ownRays;
uniform vec3 sunlight, seaColor;
uniform float seconds;

const float pi=3.14159265;

vec3 axisOf(int k) { return vec3(k==0,k==1,k==2); }

struct Surfel { vec3 p, n, u, v; };
Surfel surfelAt(vec2 st) {
  Surfel s;
  if(block>=blockCount) {
    float around=(st.x-.5)*2.*pi, polar=st.y*pi;
    s.n=vec3(cos(around)*sin(polar),sin(around)*sin(polar),cos(polar));
    s.p=ball.xyz+s.n*ball.w;
    s.u=vec3(-sin(around),cos(around),0.);
    s.v=cross(s.n,s.u);
    return s;
  }
  vec3 low=texelFetch(faceTable,ivec2(6,block),0).xyz, high=texelFetch(faceTable,ivec2(7,block),0).xyz;
  int k=facing.x;
  s.u=axisOf((k+1)%3);
  s.v=axisOf((k+2)%3);
  s.n=axisOf(k)*(facing.y==1 ? 1. : -1.);
  s.p=mix(low,high,s.u*st.x+s.v*st.y+axisOf(k)*float(facing.y));
  return s;
}

// Water casts no shadow. It is marked by a leaf number above 10000.
bool occluded(vec3 o,vec3 d,float reach) {
  vec3 inv=1./(d+vec3(1e-7));
  for(int i=0;i<nodeCount;) {
    vec4 a=texelFetch(nodes,ivec2(i,0),0), b=texelFetch(nodes,ivec2(i,1),0);
    vec3 s=(a.xyz-o)*inv, t=(b.xyz-o)*inv, lo=min(s,t), hi=max(s,t);
    float near=max(max(lo.x,lo.y),lo.z), far=min(min(hi.x,hi.y),hi.z);
    bool hit=near<=far && far>0. && near<reach;
    if(hit && a.w>=0. && a.w<9999.) return true;
    i=hit ? i+1 : int(b.w);
  }
  if(ball.w>0.) {
    vec3 c=ball.xyz-o;
    float along=dot(c,d);
    float gap=ball.w*ball.w-dot(c,c)+along*along;
    if(gap>0. && along-sqrt(gap)>0. && along-sqrt(gap)<reach) return true;
  }
  return false;
}
// The nearest block along a ray: its number, or -1, or blockCount for the ball.
int nearest(vec3 o,vec3 d,out float best) {
  vec3 inv=1./(d+vec3(1e-7));
  int found=-1;
  best=1e9;
  for(int i=0;i<nodeCount;) {
    vec4 a=texelFetch(nodes,ivec2(i,0),0), b=texelFetch(nodes,ivec2(i,1),0);
    vec3 s=(a.xyz-o)*inv, t=(b.xyz-o)*inv, lo=min(s,t), hi=max(s,t);
    float near=max(max(lo.x,lo.y),lo.z), far=min(min(hi.x,hi.y),hi.z);
    bool hit=near<=far && far>0. && near<best;
    if(hit && a.w>=0. && near>0.) { best=near; found=int(a.w)%10000; }
    i=hit ? i+1 : int(b.w);
  }
  if(ball.w>0.) {
    vec3 c=ball.xyz-o;
    float along=dot(c,d), gap=ball.w*ball.w-dot(c,c)+along*along;
    float t=gap>0. ? along-sqrt(gap) : -1.;
    if(t>0. && t<best) { best=t; found=blockCount; }
  }
  return found;
}
bool buried(vec3 p) {
  for(int i=0;i<nodeCount;) {
    vec4 a=texelFetch(nodes,ivec2(i,0),0), b=texelFetch(nodes,ivec2(i,1),0);
    bool within=all(greaterThan(p,a.xyz)) && all(lessThan(p,b.xyz));
    if(within && a.w>=0. && a.w<9999.) return true;
    i=within ? i+1 : int(b.w);
  }
  return false;
}

vec2 scatter(int i,vec2 shift) {
  return fract(shift+float(i+1)*vec2(.7548776662,.5698402910));
}
vec2 noiseAt(vec2 q) {
  uvec2 h=uvec2(q)*uvec2(1597334677u,3812015801u);
  uint n=(h.x^h.y)*1597334677u;
  n^=n>>15;
  return vec2(n&65535u,(n*2246822519u)>>16)/65536.;
}

// A step's top lies partly under the next step. Where the centre of a texel
// is covered, look for an open point elsewhere in the texel.
bool openPoint(out Surfel s,out vec3 p) {
  vec2 texel=vec2(dFdx(spot.x),dFdy(spot.y));
  for(int i=0;i<9;i++) {
    s=surfelAt(i==0 ? spot : spot+(scatter(i,vec2(0.))-.5)*texel);
    p=s.p+s.n*.6;
    if(!buried(p)) return true;
  }
  return false;
}

#ifdef DIRECT
layout(location=0) out vec4 shadows;   // two own lights, sun, valid
layout(location=1) out vec4 crossed;   // light of the neighbouring spaces
layout(location=2) out vec4 total;     // every direct light together
layout(location=3) out vec4 slanted;   // which way the crossed light leans, 0 to 1,
                                       // and how open the nearest half metre is
void main() {
  Surfel s;
  vec3 p;
  shadows=crossed=total=slanted=vec4(0.);
  if(!openPoint(s,p)) return;
  shadows.a=crossed.a=total.a=1.;
  vec2 slant=vec2(0.);
  float slantShare=1e-6;
  int group=block>=blockCount ? 0 : int(texelFetch(faceTable,ivec2(8,block),0).x);
  vec2 shift=noiseAt(gl_FragCoord.xy);
  for(int e=0;e<emitterCount;e++) {
    vec4 centre=texelFetch(emitters,ivec2(0,e),0), color=texelFetch(emitters,ivec2(3,e),0);
    vec4 u4=texelFetch(emitters,ivec2(1,e),0);
    vec3 u=u4.xyz, v=texelFetch(emitters,ivec2(2,e),0).xyz;
    bool own=int(color.w)==group, lamp=centre.w>0.;
    float area=lamp ? 1. : 4.*length(u)*length(v);
    vec3 back=lamp ? vec3(0.) : normalize(cross(u,v));
    vec3 way=centre.xyz-p;
    float d2=dot(way,way);
    float brightest=max(color.r,max(color.g,color.b));
    // Skip what could not add a visible amount.
    if(!own && brightest*area/max(d2-dot(u,u)-dot(v,v),1.)<8e-4) continue;
    if(lamp) {
      vec3 toward=normalize(way);
      u=normalize(abs(toward.z)<.9 ? cross(toward,vec3(0,0,1)) : cross(toward,vec3(1,0,0)))*centre.w;
      v=cross(toward,u);
    }
    int count=own ? ownRays : CROSS_RAYS;
    // Like Unreal, a shadow is the hidden share of the light's solid angle,
    // whatever angle the light arrives at.
    float seen=0., whole=0., arriving=0.;
    vec2 lean=vec2(0.);
    for(int i=0;i<count;i++) {
      vec2 r=scatter(i,shift);
      vec2 q=lamp ? sqrt(r.x)*vec2(cos(r.y*2.*pi),sin(r.y*2.*pi)) : r*2.-1.;
      vec3 l=centre.xyz+u*q.x+v*q.y-p;
      float d=length(l);
      l/=d;
      float weight=(lamp ? 1. : max(0.,dot(l,back)))/max(d*d,16.);
      if(weight<=0.) continue;
      whole+=weight;
      float up=dot(s.n,l);
      arriving+=weight*max(0.,up);
      if(up>0. && !occluded(p,l,d)) {
        seen+=weight;
        lean+=weight*vec2(dot(l,s.u),dot(l,s.v));
      }
    }
    float fade=1.-d2*d2/1e16;
    float part=whole>0. ? seen/whole : 0.;
    vec3 light=color.rgb*(area*arriving*part/float(count)*max(0.,fade)*max(0.,fade));
    total.rgb+=light;
    if(own) shadows.rg+=part*vec2(u4.w<.5,u4.w>.5);
    else {
      crossed.rgb+=light;
      if(seen>0.) {
        // The lean is relative to the light that arrives square to the surface.
        float bright=dot(light,vec3(.2126,.7152,.0722));
        slant+=bright*lean/max(arriving*part,1e-9);
        slantShare+=bright;
      }
    }
  }
  if(sunlight.r>0. && dot(s.n,airSun)>0.) {
    vec3 side=normalize(cross(airSun,vec3(0,0,1))), up=cross(side,airSun);
    for(int i=0;i<SUN_RAYS;i++) {
      vec2 r=scatter(i,shift);
      vec2 q=.0131*sqrt(r.x)*vec2(cos(r.y*2.*pi),sin(r.y*2.*pi));
      if(!occluded(p,normalize(airSun+side*q.x+up*q.y),1e7)) shadows.b+=1./float(SUN_RAYS);
    }
    total.rgb+=sunlight*dot(s.n,airSun)*shadows.b;
  }
  // Rays of evenly spread lengths make near walls count more than far ones.
  float free=0.;
  for(int i=0;i<CORNER_RAYS;i++) {
    vec2 r=scatter(i,shift), q=sqrt(r.x)*vec2(cos(r.y*2.*pi),sin(r.y*2.*pi));
    float reach=50.*fract(shift.x+float(i)*.6180339887);
    if(!occluded(p,s.u*q.x+s.v*q.y+s.n*sqrt(1.-r.x),reach)) free+=1./float(CORNER_RAYS);
  }
  slanted=vec4(clamp(slant/slantShare/4.,-1.,1.)*.5+.5,free,1.);
}
#endif

#ifdef GATHER
uniform sampler2D direct, shadowed, bounced, ltcShape, ltcScale;
uniform bool first;
layout(location=0) out vec4 light;
layout(location=1) out vec4 bent;      // which way the light leans, 0 to 1
layout(location=2) out vec4 skimming;  // light arriving low from u, -u, v and -v, as
                                       // a quarter of its ratio to the average

// The mean colour of the concrete, relative to its green.
const vec3 warmth=vec3(1.015,1.,.93);

vec3 stored(vec4 rect,vec2 st) {
  vec2 full=vec2(textureSize(direct,0)), part=vec2(textureSize(bounced,0));
  vec2 q=(rect.xy+st*rect.zw)/full;
  vec4 a=textureLod(direct,clamp(q,(rect.xy+.5)/full,(rect.xy+rect.zw-.5)/full),0.);
  vec4 b=first ? vec4(0.) : textureLod(bounced,clamp(q,rect.xy/full+.5/part,(rect.xy+rect.zw)/full-.5/part),0.);
  return a.rgb+b.rgb;
}
// What a rough surface mirrors of its own lights. It carries light far along
// floors. As in Unreal, only the last bounce before the eye has it.
vec3 sheen(int row,vec4 rect,vec2 st,vec3 p,vec3 n,vec3 view) {
  vec4 owner=texelFetch(faceTable,ivec2(8,row),0);
  vec2 full=vec2(textureSize(shadowed,0));
  vec2 open=textureLod(shadowed,clamp(rect.xy+st*rect.zw,rect.xy+.5,rect.xy+rect.zw-.5)/full,0.).rg;
  float rough=n.z>.5 ? owner.w : .8;
  vec2 uv=LTC_Uv(n,view,rough);
  vec4 shape=textureLod(ltcShape,uv,0.);
  vec2 amount=textureLod(ltcScale,uv,0.).xy;
  mat3 inverse=mat3(vec3(shape.x,0.,shape.y),vec3(0.,1.,0.),vec3(shape.z,0.,shape.w));
  vec3 sum=vec3(0.);
  for(int i=0;i<int(owner.z);i++) {
    int e=int(owner.y)+i;
    vec4 centre=texelFetch(emitters,ivec2(0,e),0);
    if(centre.w>0. || open[i]<=0.) continue;
    vec3 u=texelFetch(emitters,ivec2(1,e),0).xyz, v=texelFetch(emitters,ivec2(2,e),0).xyz;
    vec3 corners[4];
    corners[0]=centre.xyz+u-v;
    corners[1]=centre.xyz-u-v;
    corners[2]=centre.xyz-u+v;
    corners[3]=centre.xyz+u+v;
    sum+=texelFetch(emitters,ivec2(3,e),0).rgb*open[i]*LTC_Evaluate(n,view,p,inverse,corners);
  }
  return sum*mix(amount.y,amount.x,.04);
}
vec3 radiance(vec3 o,vec3 d) {
  float t;
  int hit=nearest(o,d,t);
  if(hit<0) return air.x>0. ? skyAt(o,d,0.) : vec3(0.);
  vec3 p=o+d*t;
  if(hit==blockCount) {
    vec3 n=(p-ball.xyz)/ball.w;
    vec2 st=vec2(atan(n.y,n.x)/(2.*pi)+.5,acos(clamp(n.z,-1.,1.))/pi);
    return stored(ballRect,st)*.2/pi;
  }
  vec4 low=texelFetch(faceTable,ivec2(6,hit),0), high=texelFetch(faceTable,ivec2(7,hit),0);
  vec3 span=max(high.xyz-low.xyz,vec3(.01)), at=(p-low.xyz)/span;
  vec3 gap=min(abs(p-low.xyz),abs(p-high.xyz));
  int k=gap.x<gap.y && gap.x<gap.z ? 0 : gap.y<gap.z ? 1 : 2;
  bool positive=d[k]<0.;
  vec4 rect=texelFetch(faceTable,ivec2(k*2+int(positive),hit),0);
  float albedo=k==2 && positive ? low.w : high.w;
  vec3 color=seaColor;
  if(rect.z>0.) {
    vec2 st=vec2(at[(k+1)%3],at[(k+2)%3]);
    color=stored(rect,st)*albedo*warmth/pi;
    #if SHEEN
      color+=sheen(hit,rect,st,p,axisOf(k)*(positive ? 1. : -1.),-d);
    #endif
  }
  return fogged(color,o,p);
}
void main() {
  Surfel s;
  vec3 p;
  light=bent=skimming=vec4(0.);
  if(!openPoint(s,p)) return;
  vec2 shift=noiseAt(gl_FragCoord.xy+vec2(first ? 7 : 131,17));
  vec2 lean=vec2(0.);
  vec4 low=vec4(0.), lowShare=vec4(0.);
  for(int i=0;i<RAYS;i++) {
    vec2 r=scatter(i,shift);
    vec2 q=sqrt(r.x)*vec2(cos(r.y*2.*pi),sin(r.y*2.*pi));
    float z=sqrt(max(1e-4,1.-r.x));
    vec3 c=radiance(p,normalize(s.u*q.x+s.v*q.y+s.n*z));
    light.rgb+=c;
    float bright=dot(c,vec3(.2126,.7152,.0722));
    lean+=q/max(z,.15)*bright;
    vec4 share=max(vec4(q.x,-q.x,q.y,-q.y),0.);
    share*=share*(1.-z)/max(z,.15);
    low+=share*bright;
    lowShare+=share;
  }
  float mean=max(1e-6,dot(light.rgb,vec3(.2126,.7152,.0722)));
  lean/=mean;
  skimming=.25*low/max(lowShare,vec4(1e-4))*float(RAYS)/mean;
  light=vec4(light.rgb*pi/float(RAYS),1.);
  bent=vec4(clamp(lean,-1.,1.)*.5+.5,0.,1.);
}
#endif

#ifdef SMOOTH
uniform sampler2D source[MAPS];
uniform float stride;
in vec4 limits;
layout(location=0) out vec4 a;
layout(location=1) out vec4 b;
#if MAPS > 2
layout(location=2) out vec4 c;
#endif
#if MAPS > 3
layout(location=3) out vec4 d;
#endif
void main() {
  ivec2 here=ivec2(gl_FragCoord.xy), low=ivec2(limits.xy+.5), high=ivec2(limits.zw+.5)-1;
  a=b=vec4(0.);
  #if MAPS > 2
    c=vec4(0.);
  #endif
  #if MAPS > 3
    d=vec4(0.);
  #endif
  float total=0.;
  for(int i=-2;i<=2;i++) for(int j=-2;j<=2;j++) {
    ivec2 q=here+ivec2(i,j)*int(stride);
    if(any(lessThan(q,low)) || any(greaterThan(q,high))) continue;
    vec4 x=texelFetch(source[0],q,0);
    float weight=exp(-SHARPNESS*float(i*i+j*j))*step(.001,x.a);
    a+=x*weight;
    b+=texelFetch(source[1],q,0)*weight;
    #if MAPS > 2
      c+=texelFetch(source[2],q,0)*weight;
    #endif
    #if MAPS > 3
      d+=texelFetch(source[3],q,0)*weight;
    #endif
    total+=weight;
  }
  if(total>0.) {
    a/=total;
    b/=total;
    #if MAPS > 2
      c/=total;
    #endif
    #if MAPS > 3
      d/=total;
    #endif
  }
}
#endif
