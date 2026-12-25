// Unreal's filmic curve with this project's settings: 5800 K white balance,
// expanded gamut and blue correction. The matrices combine the steps that
// follow one another in the engine's colour grading table.
const mat3 sceneToAp1=mat3(0.59887,0.07009,0.02293, 0.32070,0.92151,0.11920, 0.04833,0.01243,0.97519);
const mat3 expandGamut=mat3(1.37041,-0.08343,-0.02579, -0.32929,1.09709,-0.09863, -0.06368,-0.01086,1.20369);
const mat3 ap1ToAp0=mat3(0.66985,0.04315,-0.00532, 0.12640,0.77239,0.00362, 0.20376,0.18446,1.00171);
const mat3 ap0ToAp1=mat3(1.45144,-0.07655,0.00832, -0.23651,1.17623,-0.00603, -0.21493,-0.09968,0.99772);
const mat3 ap1ToScreen=mat3(1.77193,-0.13537,-0.02494, -0.69777,1.28021,-0.14473, -0.07415,-0.14485,1.16967);
const vec3 ap1Luminance=vec3(.2722287,.6740818,.0536895);

vec3 toneCurve(vec3 c) {
  // Slope .88, toe .55, shoulder .26, white clip .04.
  const float slope=.88, toeScale=.45, shoulderScale=.78;
  const float middle=.18/toeScale-1.;
  float toeMatch=log2(.18)*.30103-.5*log((1.+middle)/(1.-middle))*(toeScale/slope);
  float straightMatch=.45/slope-toeMatch;
  float shoulderMatch=.26/slope-straightMatch;
  vec3 x=log2(max(c,1e-10))*.30103;
  vec3 straight=slope*(x+straightMatch);
  vec3 toe=2.*toeScale/(1.+exp((-2.*slope/toeScale)*(x-toeMatch)));
  vec3 shoulder=1.04-2.*shoulderScale/(1.+exp((2.*slope/shoulderScale)*(x-shoulderMatch)));
  toe=mix(straight,toe,vec3(lessThan(x,vec3(toeMatch))));
  shoulder=mix(straight,shoulder,vec3(greaterThan(x,vec3(shoulderMatch))));
  vec3 t=clamp((x-toeMatch)/(shoulderMatch-toeMatch),0.,1.);
  if(shoulderMatch<toeMatch) t=1.-t;
  return mix(toe,shoulder,(3.-2.*t)*t*t);
}

float saturationOf(vec3 c) {
  float high=max(c.r,max(c.g,c.b)), low=min(c.r,min(c.g,c.b));
  return (max(high,1e-10)-max(low,1e-10))/max(high,.01);
}

// Dark, saturated colours glow slightly and strong reds lose some light.
vec3 redAndGlow(vec3 c) {
  float saturation=saturationOf(c);
  float chroma=sqrt(max(0.,c.b*(c.b-c.g)+c.g*(c.g-c.r)+c.r*(c.r-c.b)));
  float yc=(c.b+c.g+c.r+1.75*chroma)/3.;
  float t=(saturation-.4)/.2;
  float bend=max(1.-abs(t*.5),0.);
  float gain=.05*(1.+sign(t)*(1.-bend*bend))*.5;
  float glow=yc<=.16/3. ? gain : yc>=.16 ? 0. : gain*(.08/yc-.5);
  c*=1.+glow;
  float hue=c.r==c.g && c.g==c.b ? 0. : degrees(atan(sqrt(3.)*(c.g-c.b),2.*c.r-c.g-c.b));
  float weight=smoothstep(0.,1.,1.-abs(2.*hue/135.));
  c.r+=weight*weight*saturation*(.03-c.r)*.18;
  return c;
}

vec3 film(vec3 color) {
  vec3 c=sceneToAp1*color;
  float luminance=dot(c,ap1Luminance);
  vec3 chroma=c/max(luminance,1e-10)-1.;
  float expand=(1.-exp2(-4.*dot(chroma,chroma)))*(1.-exp2(-4.*luminance*luminance));
  c=mix(c,expandGamut*c,expand);
  c=max(ap0ToAp1*redAndGlow(ap1ToAp0*c),0.);
  c=toneCurve(mix(vec3(dot(c,ap1Luminance)),c,.96));
  c=max(mix(vec3(dot(c,ap1Luminance)),c,.93),0.);
  return max(ap1ToScreen*c,0.);
}
