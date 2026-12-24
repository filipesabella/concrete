// Project scans in world centimetres. Unreal's X points north (our Y).
vec3 face=normalize(worldFace);
#ifdef DOORS
  vec3 spill=doorLight(place,face);
#endif
bool upright=abs(face.z)<.7;
bool top=face.z>.7 && !piece;
bool wall=upright && !piece;
vec3 across=upright && abs(face.y)>.7 ? vec3(1,0,0) : vec3(0,1,0);
vec3 down=upright ? vec3(0,0,-1) : vec3(1,0,0);
float above=place.z-floorLevel;
vec2 p=vec2(dot(place,across),upright ? -above : place.x);
bool turned=piece && dot(halfSize,across)>dot(halfSize,abs(down))*1.2;
if(piece) {
  p=vec2(dot(local,across),dot(local,down));
  if(turned) p=p.yx;
}
int side=int(floor((dot(place,face)+7.3)/360.))*4+(upright ? (abs(face.y)>.7 ? 1 : 2) : 0);
vec2 pour=vec2(360.,top || form!=0 ? 360. : 270.);
vec2 cell=piece ? vec2(0.) : floor(p/pour);
vec2 inside=p-cell*pour;
vec2 boards=vec2(cell.x,form==1 && !top ? 0. : cell.y);
vec2 randoms=vec2(grain(boards,side),grain(cell,side+1000003));
bool panels=!top && form==2;
float flip=panels || grain(boards,side+3000017)<.5 ? 1. : -1.;
vec2 shift=randoms;
if(panels) {
  vec2 grid=vec2(.25,.5);
  shift=vec2(.265,.29)+grid*floor(shift/grid);
}
if(piece) shift=vec2(.295,grain((place-local).yx/10.,side));
float extent=top ? 270. : form==0 ? 250. : 360.;
vec2 scaleUV=vec2(flip,1.)/extent;
vec2 coord=inside*scaleUV+shift;
vec2 dx=dFdx(p)*scaleUV, dy=dFdy(p)*scaleUV;
vec3 tint=top ? textureGrad(floorColor,coord,dx,dy).rgb : textureGrad(wallColor,coord,dx,dy).rgb;
vec3 surface=top ? textureGrad(floorSurface,coord,dx,dy).rgb : textureGrad(wallSurface,coord,dx,dy).rgb;
vec2 relief=top ? textureGrad(floorBump,coord,dx,dy).rg : textureGrad(wallBump,coord,dx,dy).rg;
vec2 slope=(relief*2.-1.)*(top ? .45 : 1.2);
if(!top) {
  float contrast=piece ? (outside ? 1.05 : .55) : form==1 ? .1 : form==0 ? .8 : 1.;
  tint*=pow(max(.01,dot(tint,vec3(1./3.)))/.27,contrast-1.);
  // Fill most scan pits with the surrounding mortar. Leave rough patches.
  float fill=panels || (piece && outside) ? 0. : 1.-smoothstep(.58,.74,field(p/210.,side+5));
  fill*=1.-smoothstep(.7,.92,surface.r);
  vec3 mortar=textureGrad(wallColor,coord,vec2(7./extent,0),vec2(0,7./extent)).rgb;
  tint=mix(tint,mortar,.85*fill);
  surface.r=mix(surface.r,1.,.85*fill);
  slope*=1.-.75*fill;
}
slope.x*=flip;
float broad=field(p/520.,side+11), fine=field(p/95.,side+23);
float pixel=max(.01,max(fwidth(p.x),fwidth(p.y)));
tint*=mix(.94,1.05,grain(cell,side+2000003))*(1.+(top ? .25 : .55)*((broad-.5)*.56+(fine-.5)*.28));
tint*=top ? .7 : piece ? .62 : mix(.9,1.07,grain(vec2(0,cell.y),side+4000037));
tint*=mix(vec3(1.02,1,.965),vec3(.985,1,1.02),randoms.x);
roughnessFactor=top ? .34+surface.g*.3 : .55+surface.g*.4;
roughnessFactor+=(fine-.5)*(top ? .05 : .14);
float occlusion=surface.r;
if(top) {
  float wear=field(p/170.+broad*1.5,side+19);
  roughnessFactor+=(wear-.5)*.1;
  float line=field(p/420.+(fine-.5)*.12,side+29);
  float crack=saturate(.16/pixel+.5-abs(line-.5)/max(.00001,fwidth(line)));
  crack*=min(1.,.24/pixel)*smoothstep(.5,.62,blobs(p/240.,side+31));
  tint*=1.-.6*crack;
} else if (!piece) slope-=slopeAt(p/130.,side+13)*.012;

if(!piece) {
  vec2 edge=min(inside,pour-inside)+(blobs(p/6.,side+31)-.5)*(top ? .1 : .7);
  float width=top ? .35 : .55;
  vec2 joint=saturate(1.6-edge/width)*min(1.,width/pixel);
  float groove=max(joint.x,joint.y);
  slope+=joint*(1.-2.*step(pour*.5,inside))*.5;
  occlusion*=1.-.75*groove;
  tint*=1.-.5*groove;
  if(!top) {
    float bleed=field(vec2(p.x/40.,cell.y*7.3),side+37);
    tint*=1.-.18*bleed*exp(-min(inside.y,pour.y-inside.y)/(3.+14.*bleed));
  }
}
if(wall && !panels) {
  vec2 tie=floor(p/(pour*.5)), delta=p-(tie+.5)*pour*.5;
  float r=length(delta), shown=min(1.,3./pixel);
  float hole=saturate((1.5-r)/pixel+.5)*shown;
  float rim=saturate(1.-abs(r-1.5)/max(.3,pixel))*shown;
  float shade=grain(tie,side+5000011);
  bool plug=shade<.7;
  float lip=smoothstep(-.2,1.,-delta.y/1.5)*(plug ? .35 : .6);
  tint*=mix(1.,(plug ? mix(.72,1.05,shade/.7) : .3)*(1.-lip),hole);
  slope=slope*(1.-hole*.8)+delta/max(r,.1)*rim*.55;
  occlusion*=1.-hole*(plug ? .3 : .85);
  float trail=delta.y>0. ? exp(-delta.y/(8.+50.*fract(shade*7.))) : 0.;
  trail*=(1.-smoothstep(.2,1.7,abs(delta.x+(blobs(p/9.,side+67)-.5)*1.2)))*shown;
  tint*=mix(vec3(1),plug ? vec3(.8,.79,.77) : vec3(.62,.5,.4),trail*(1.-hole)*(.5+.5*damp));
}
if(wall) {
  float lean=blobs(p/vec2(30,90),side+41)*.5;
  float thin=blobs(vec2(p.x/5.+lean,p.y/700.),side+43);
  float wide=blobs(vec2(p.x/38.+lean*.4,cell.y),side+47);
  float runoff=exp(-inside.y/(30.+70.*wide));
  float stain=chamfer>.5 ? exp(-max(0.,halfSize.z-local.z)/160.) : 0.;
  stain=saturate(stain+runoff*.8)*smoothstep(.45,1.,thin*.85+wide*.3)*mix(.35,1.,damp);
  tint*=mix(vec3(1),vec3(.7,.69,.67),stain*(outside ? 1. : .7));
  float lime=smoothstep(.8,.95,blobs(vec2(p.x/17.,cell.y*3.1),side+53));
  tint=mix(tint,vec3(.42),lime*thin*runoff*.2*mix(.4,1.,damp));
}

float rainAmount=raining ? 1. : 0.;
float shade=0.;
vec2 toWall=min(place.xy-rainBounds.xy,rainBounds.zw-place.xy);
float wallDistance=min(toWall.x,toWall.y);
if(raining && shelterMax.z>shelterMin.z && place.z<=shelterMin.z+.1
   && above>=-.1 && wallDistance>=-5.) {
  // Only the free edge admits sky. The other three sides meet the walls.
  vec2 low=mix(vec2(1e5),place.xy-shelterMin.xy,greaterThan(shelterMin.xy,rainBounds.xy));
  vec2 high=mix(vec2(1e5),shelterMax.xy-place.xy,lessThan(shelterMax.xy,rainBounds.zw));
  vec2 inset=min(low,high);
  float depth=min(inset.x,inset.y);
  // The farther below the slab, the more gradually the sky disappears.
  float spread=42.+.65*(shelterMin.z-place.z);
  shade=.5+.5*depth/sqrt(depth*depth+spread*spread);
  float fringe=depth+(broad-.5)*95.+(fine-.5)*35.;
  rainAmount=1.-smoothstep(-65.,95.,fringe);
}
// Buildings standing in the sea have their own waterline. The room's
// floor height would leave a horizontal tide mark across every facade.
bool offshore=raining && place.z-local.z-halfSize.z<seaLevel;
float wet=rainAmount*(top ? .85 : piece ? mix(.35,.75,saturate(face.z)) : wall ? .1+.4*broad : 0.);
if(wall) {
  float rise=damp*(25.+150.*field(vec2(p.x/170.,0),side+59));
  float height=offshore ? place.z-seaLevel : above;
  if(offshore) {
    // Broad runoff crosses several pours and remains visible after the
    // fine streaks have disappeared into the mist.
    float runoff=field(p/vec2(125.,1150.),side+71);
    wet=max(wet,smoothstep(.35,.8,runoff));
    wet=max(wet,1.-smoothstep(0.,280.+180.*runoff,height));
  }
  if(height> -20.) wet=max(wet,damp*saturate((rise-height)/45.+fine-.5));
  else if(!staircase) wet=.9;
}
float puddle=0.;
if(top && !staircase) {
  float lie=field(p/330.,side+61)+(surface.b-.5)*.05;
  float threshold=outside ? .52-.05*rainAmount : 1.-.4*damp;
  puddle=smoothstep(threshold,threshold+.035,lie);
  // At grazing angles a reflection texel can straddle the wall and
  // pick up sky beyond it. Keep a damp contact strip at the perimeter.
  if(raining && abs(above)<.5) puddle*=smoothstep(0.,28.,wallDistance);
  wet=max(wet,smoothstep(threshold-.12,threshold+.02,lie));
  #ifdef DOORS
    // The covered part of the threshold dries before the first step.
    wet*=1.-spill.z;
    puddle*=1.-spill.z;
  #endif
}
tint*=mix(vec3(1),top ? vec3(.7,.695,.685) : vec3(.62,.615,.605),wet);
roughnessFactor=mix(roughnessFactor*(1.-.4*wet),.04,puddle);
slope*=1.-.97*puddle;
if(rainAmount>0. && puddle>0.) slope+=rings(place.yx,seconds,pixel)*.3*puddle*rainAmount;
if(turned) slope=slope.yx;
vec3 castNormal=normalize(face*sqrt(saturate(1.-dot(slope,slope)))+across*slope.x+down*slope.y);
if(chamfer>.5) {
  float chip=field((place.yx+place.z)/7.,71);
  float width=(1.6+3.5*smoothstep(.66,.86,chip))*(piece ? .5 : 1.);
  vec3 worn=saturate((width-halfSize+abs(local))/max(.5,pixel))*(1.-abs(face));
  if(chamfer<1.5 && !top) worn=vec3(0,0,local.z>0. && upright ? worn.z : 0.);
  float amount=max(worn.x,max(worn.y,worn.z));
  castNormal=normalize(castNormal+worn*sign(local)*.7);
  tint*=1.+amount*.12*(1.-wet);
  roughnessFactor=mix(roughnessFactor,.85,amount*.7);
}
normal=mat3(viewMatrix)*castNormal;
diffuseColor.rgb=tint*mix(.3,1.,occlusion);
