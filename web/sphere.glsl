// The scans are world-aligned. Blend three projections in Unreal coordinates.
vec3 outward=normalize(local.yxz), mould=outward*radius;
float pixel=max(length(dFdx(mould)),length(dFdy(mould)));
float lot=fract(radius*.618);
vec3 w=pow(abs(outward),vec3(6));
w/=dot(w,vec3(1));
vec3 p=mould/230.+vec3(.13,.57,.31)+lot;
#define SIDES(tex) (texture2D(tex,p.yz).rgb*w.x + texture2D(tex,p.xz+.37).rgb*w.y + texture2D(tex,p.xy+.71).rgb*w.z)
vec3 tint=SIDES(scan);
vec3 surface=SIDES(surfaceMap);
#undef SIDES
vec2 bx=texture2D(bumpScan,p.yz).rg*2.-1.;
vec2 by=texture2D(bumpScan,p.xz+.37).rg*2.-1.;
vec2 bz=texture2D(bumpScan,p.xy+.71).rg*2.-1.;
vec3 bump=(vec3(0,bx)*w.x+vec3(by.x,0,by.y)*w.y+vec3(bz,0)*w.z)*.5;
#define CLOUDS(s,k) dot(w,vec3(field(mould.yz/s+lot*9.,k),field(mould.xz/s+lot*9.,k+40),field(mould.xy/s+lot*9.,k+80)))
float broad=CLOUDS(150.,501), fine=CLOUDS(26.,509);
#undef CLOUDS
tint*=.78*(1.+(broad-.5)*.5+(fine-.5)*.22);
float rough=.55+surface.g*.3+(fine-.5)*.15;

// A hairline at the join and vertical stains around the circumference.
float polar=acos(clamp(outward.z,-1.,1.)), along=polar*radius;
float horizontal=max(length(outward.xy),.001);
vec2 radial=outward.xy/horizontal;
float shown=max(.35,pixel);
float joint=saturate(1.5-abs(mould.z+(blobs(radial*14.,521)-.5)*.5)/shown)*.35/shown;
tint*=(outward.z>0. ? 1.02 : .97)*(1.-.4*joint);
float streak=blobs(radial*9.+along/400.,523)*.6+blobs(radial*23.,525)*.4;
tint*=1.-.16*smoothstep(.45,.85,streak)*smoothstep(.35,1.3,polar)*(1.-smoothstep(1.9,2.9,polar));
bool sheltered=all(greaterThan(local.xy,dryMin.xy)) && all(lessThan(local,dryMax));
float wet=raining && !sheltered ? saturate(.15+.8*smoothstep(-.5,.5,outward.z)+(streak-.5)*.6) : 0.;
float film=wet*.4;
if(dripping) {
  vec2 lean=vec2(field(radial*2.3+along/31.,531),field(radial*2.3-along/37.+5.,533))-.5;
  vec2 lane=radial*3.7+lean*1.15+11.+lot*7.;
  float lanes=blobs(lane,535)*.78+blobs(radial*13.+lean*2.5+23.,537)*.22;
  float edge=.6+.2*blobs(radial*1.7+along/160.+3.,539);
  float cap=1.-smoothstep(.38,.5,polar-(lanes-.5)*1.3+(fine-.5)*.5);
  float foot=smoothstep(2.6,2.8,polar+(lanes-.5)*.9);
  float rivulet=smoothstep(edge,edge+.035,lanes+.16*(1.-smoothstep(.4,1.1,polar)));
  film=max(max(cap,foot),rivulet);
  float absorbed=lanes+.1*(1.-smoothstep(.5,1.2,polar))+.2*smoothstep(2.,2.8,polar)+(fine-.5)*.3;
  wet=max(film,smoothstep(edge-.13,edge-.04,absorbed)*.7);
  float ripple=0., swell=0.;
  for(int i=0;i<6;i++) {
    float age=dropAge(seconds-landing,i);
    if(age<=0.) continue;
    float d=along-age*55.;
    ripple+=sin(d*.8)*exp(-d*d*.012-age*1.1)*saturate(age*10.);
    swell-=d/9.*exp(-d*d/160.)*saturate(age*2.);
  }
  vec2 steep=slopeAt(lane,535);
  float rim=steep.x*radial.y-steep.y*radial.x;
  vec3 down=vec3(radial*outward.z,-horizontal), across=vec3(-radial.y,radial.x,0);
  float wave=slopeAt(vec2(along/7.-seconds*1.6,dot(radial,vec2(5,3))),541).x;
  bump*=1.-.9*film;
  bump+=down*film*saturate(1.6-pixel/4.)*(.3*ripple+.16*swell*rivulet+.03*wave)
       +across*rim*.3*rivulet*(1.-cap)*(1.-foot);
}
tint*=mix(vec3(1),vec3(.6,.595,.585),wet);
roughnessFactor=mix(rough*(1.-.25*wet),.05,film*(dripping ? 1. : .6));
float occlusion=surface.r*(1.-.6*joint);
vec3 castNormal=normalize(outward+bump-outward*dot(outward,bump)).yxz;
normal=mat3(viewMatrix)*castNormal;
diffuseColor.rgb=tint;
