float dice(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * vec3(.1031, .1030, .0973));
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
float clouds(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3. - 2. * f);
  return mix(mix(dice(i), dice(i + vec2(1,0)), f.x),
             mix(dice(i + vec2(0,1)), dice(i + 1.), f.x), f.y);
}

// Same lattice and salts as the source materials. The first 16-bit PCG
// component determines each pour, stain and puddle in world space.
float grain(vec2 cell, int salt) {
  uvec3 p = uvec3(ivec3(floor(cell),salt)) * 1664525u + 1013904223u;
  p.x += p.z*p.y;
  p.y += p.x*p.z;
  p.z += p.y*p.x;
  return float((p.x+p.y*p.z)>>16u)/65535.;
}
float blobs(vec2 p,int salt) {
  vec2 i=floor(p), f=smoothstep(vec2(0),vec2(1),fract(p));
  return mix(mix(grain(i,salt),grain(i+vec2(1,0),salt),f.x),
             mix(grain(i+vec2(0,1),salt),grain(i+1.,salt),f.x),f.y);
}
float field(vec2 p,int salt) {
  return blobs(p,salt)*.5 + blobs(p*2.03+7.1,salt+1)*.27
       + blobs(p*4.1+3.7,salt+2)*.15 + blobs(p*8.3+1.3,salt+3)*.08;
}
vec2 slopeAt(vec2 p,int salt) {
  vec2 i=floor(p), f=fract(p), s=f*f*(3.-2.*f);
  float a=grain(i,salt), b=grain(i+vec2(1,0),salt);
  float c=grain(i+vec2(0,1),salt), d=grain(i+1.,salt);
  return 6.*f*(1.-f)*vec2(mix(b-a,d-c,s.y), mix(c-a,d-b,s.x));
}
vec2 rings(vec2 p, float time, float pixel) {
  vec2 sum=vec2(0.);
  for (int i=0;i<4;i++) {
    float size=62.+17.*float(i);
    vec2 grid=p/size+float(i)*.37, cell=floor(grid);
    float t=time*.8+grain(cell,300+i)*8., age=fract(t);
    int salt=400+i+16*int(floor(t));
    vec2 centre=(vec2(grain(cell,salt),grain(cell,salt+8))-.5)*.28;
    vec2 delta=(fract(grid)-.5-centre)*size;
    float r=max(length(delta),.01), behind=r-age*size*.28;
    sum+=delta/r*sin(behind*.95)*exp(-behind*behind*.05)*(1.-age)*step(grain(cell,salt+12),.4)*.6;
  }
  return sum*clamp(1.6-pixel/4.,0.,1.);
}

// The cap, rivulets and pool sample the same fall with their own travel delay.
float dropAge(float time,int back) {
  float n=floor(time/2.2)-float(back);
  return time-(n+.6*grain(vec2(n,0),900))*2.2;
}
