struct Door {
  vec3 origin;
  vec2 outward, size;
};
uniform Door doors[DOORS];

// Diffuse gain, blend with the original lighting, and cover from rain.
vec3 doorLight(vec3 point, vec3 face) {
  for(int i=0;i<DOORS;i++) {
    Door door=doors[i];
    vec3 p=point-door.origin;
    float depth=dot(p.xy,door.outward);
    float width=door.size.x;
    if(depth<=-width || depth>=width*3.5) continue;
    float across=abs(dot(p.xy,door.outward.yx));
    // The lintel shades the wet floor a little way out into the room.
    bool threshold=raining && face.z>.5 && abs(p.z)<.1;
    if(depth<=0.) {
      if(!threshold || across>=width*1.5) continue;
      float distanceToDoor=length(vec2(depth,max(0.,across-width*.5)));
      return vec3(.55,.65*(1.-smoothstep(0.,width,distanceToDoor)),0.);
    }
    float clearance=min(p.z,door.size.y-p.z);
    // Include the first steps above or below the threshold (1:2 slope).
    if(across>width*.5+.1 || clearance<-.1-depth*.5) continue;
    if((p.z-door.size.y*.5)*face.z>0.) continue;
    // The jambs see less of the room near the lintel and the floor.
    float edge=abs(face.z)>.5 ? width*.5-across : clearance;
    float contact=mix(.67,1.,smoothstep(0.,width*.77,edge));
    float reach=depth/width;
    float light=exp(-.66*reach)*contact;
    float cover=smoothstep(0.,18.,depth);
    float weight=cover;
    #if NUM_HEMI_LIGHTS > 0
      light*=face.z<-.5 ? .41 : face.z>.5 ? .54 : .39;
      if(threshold) {
        light=mix(.55,light,cover);
        weight=mix(.65,1.,cover);
      }
    #else
      vec2 energy=texelFetch(visibilityMap,ivec2(i,textureSize(visibilityMap,0).y-1),0).ba;
      // Reuse the room fill's hue for the light collected at the door.
      float spill=.36*energy.x+.14*energy.y*bounceRange;
      light*=1.+spill/max(.001,ambientLightColor.r*RECIPROCAL_PI);
      if(face.z<-.5) light*=.57;
    #endif
    return vec3(light,weight*(1.-smoothstep(1.7,3.5,reach)),cover);
  }
  return vec3(0.);
}
