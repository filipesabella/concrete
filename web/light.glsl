// Direct light from a space's own emitters, shadowed by the baked atlas,
// plus the traced indirect light. Everything here is in world space.
flat varying float atlasRow;
uniform highp sampler2D faceTable;
uniform sampler2D shadowAtlas, crossAtlas, slantAtlas, bounceAtlas, leanAtlas, skimAtlas, ltcShape, ltcScale;
uniform vec4 lampAt[2];      // the last component is a lamp's radius
uniform vec3 lampAcross[2], lampAlong[2], lampColor[2];
uniform float lampGlow[2];     // light of the glowing surface itself, while in view
#ifdef BALL
  uniform vec4 ballRect;
#endif

struct Baked { float corner; vec4 shadows; vec3 crossed, bounced; vec2 slant, lean; vec4 skim; vec3 u, v; };

Baked bakedAt(vec3 p,vec3 n) {
  Baked b;
  vec4 rect;
  vec2 spot;
  #ifdef BALL
    rect=ballRect;
    spot=vec2(atan(n.y,n.x)/6.2831853+.5,acos(clamp(n.z,-1.,1.))/3.14159265);
    b.u=normalize(vec3(-n.y,n.x,1e-5));
    b.v=cross(n,b.u);
  #else
    int row=int(atlasRow+.5);
    vec3 size=abs(n);
    int k=size.x>.5 ? 0 : size.y>.5 ? 1 : 2;
    rect=texelFetch(faceTable,ivec2(k*2+int(n[k]>0.),row),0);
    vec3 low=texelFetch(faceTable,ivec2(6,row),0).xyz, high=texelFetch(faceTable,ivec2(7,row),0).xyz;
    vec3 at=(p-low)/max(high-low,vec3(.01));
    spot=vec2(at[(k+1)%3],at[(k+2)%3]);
    b.u=vec3(k==2,k==0,k==1);
    b.v=vec3(k==1,k==2,k==0);
  #endif
  vec2 full=vec2(textureSize(shadowAtlas,0)), part=vec2(textureSize(bounceAtlas,0));
  vec2 q=(rect.xy+clamp(spot,0.,1.)*rect.zw)/full;
  vec2 fine=clamp(q,(rect.xy+.5)/full,(rect.xy+rect.zw-.5)/full);
  vec2 coarse=clamp(q,rect.xy/full+.5/part,(rect.xy+rect.zw)/full-.5/part);
  b.shadows=textureLod(shadowAtlas,fine,0.);
  b.crossed=textureLod(crossAtlas,fine,0.).rgb;
  vec3 slant=textureLod(slantAtlas,fine,0.).rgb;
  b.slant=(slant.rg*2.-1.)*4.;
  b.corner=slant.b;
  b.bounced=textureLod(bounceAtlas,coarse,0.).rgb;
  b.lean=textureLod(leanAtlas,coarse,0.).rg*2.-1.;
  b.skim=textureLod(skimAtlas,coarse,0.)*4.;
  return b;
}

#if !defined(FAR_SUN) && defined(USE_SHADOWMAP) && NUM_DIR_LIGHT_SHADOWS > 0
// The shadow map covers the room. The baked shadows serve what lies around it,
// and close the thin gaps that the map leaves where blocks meet.
float sunShadow(float mapped,vec4 spot) {
  float baked=bakedAt(place,normalize(worldFace)).shadows.b;
  return all(lessThan(abs(spot.xy-.5),vec2(.5))) ? mapped*smoothstep(0.,.1,baked) : baked;
}
#endif

// Unreal's rays along the screen end where its radiance cache takes over,
// farther out the farther the surface is from the camera.
float glowReach(vec3 p) {
  vec3 away=abs(p-cameraPosition);
  return 361.*max(1.,max(away.x,max(away.y,away.z))/1750.);
}

// They miss a face that the camera hardly sees, such as the underside of a
// lamp at eye level. Surfaces straight in front of that face lose the glow.
// way leads from the light to the surface, and face is the direction that the
// glowing side points in.
float glowShown(vec3 way,vec3 face,vec3 c) {
  // Where a wall meets the edge of a panel, way can be zero.
  float toward=dot(way,face)/max(length(way),1e-4), seen=dot(normalize(cameraPosition-c),face)*sign(toward);
  return 1.-toward*toward*(1.-smoothstep(.08,.16,seen));
}

void lightFrom(int i,float shadow,vec3 p,vec3 n,vec3 view,PhysicalMaterial material,inout ReflectedLight result) {
  vec3 color=lampColor[i]*shadow;
  vec3 way=lampAt[i].xyz-p;
  float d2=dot(way,way), fade=max(0.,1.-d2*d2/1e16);
  color*=fade*fade;
  if(lampAt[i].w>0.) {
    vec3 l=way/sqrt(d2);
    vec3 lux=color*max(0.,dot(n,l))/max(d2,lampAt[i].w*lampAt[i].w);
    float glow=lampGlow[i]*glowShown(-l,vec3(0.,0.,1.),lampAt[i].xyz)*(1.-smoothstep(.6,1.,sqrt(d2)/glowReach(p)));
    result.directDiffuse+=lux*(1.+glow)*BRDF_Lambert(material.diffuseColor);
    result.directSpecular+=lux*BRDF_GGX(l,view,n,material);
    return;
  }
  vec3 u=lampAcross[i], v=lampAlong[i], c=lampAt[i].xyz;
  vec3 corners[4];
  corners[0]=c+u-v;
  corners[1]=c-u-v;
  corners[2]=c-u+v;
  corners[3]=c+u+v;
  vec2 uv=LTC_Uv(n,view,material.roughness);
  vec4 shape=texture2D(ltcShape,uv), amount=texture2D(ltcScale,uv);
  mat3 inverse=mat3(vec3(shape.x,0.,shape.y),vec3(0.,1.,0.),vec3(shape.z,0.,shape.w));
  vec3 fresnel=material.specularColor*amount.x+(1.-material.specularColor)*amount.y;
  result.directSpecular+=color*fresnel*LTC_Evaluate(n,view,p,inverse,corners);
  result.directDiffuse+=color*material.diffuseColor*LTC_Evaluate(n,view,p,mat3(1.),corners);
  if(lampGlow[i]<=0.) return;
  // The part of the panel within reach, as a square of the same area.
  float across=length(u), along=length(v), reach=glowReach(p);
  vec3 a=u/across, b=v/along, off=p-c;
  float height=dot(off,cross(a,b)), span=.886*sqrt(max(0.,reach*reach-height*height));
  vec2 at=vec2(dot(off,a),dot(off,b)), size=vec2(across,along);
  vec2 low=clamp(at-span,-size,size), high=clamp(at+span,-size,size);
  if(any(lessThanEqual(high-low,vec2(.1)))) return;
  corners[0]=c+a*high.x+b*low.y;
  corners[1]=c+a*low.x+b*low.y;
  corners[2]=c+a*low.x+b*high.y;
  corners[3]=c+a*high.x+b*high.y;
  vec3 near=off-a*clamp(at.x,-across,across)-b*clamp(at.y,-along,along);
  color*=lampGlow[i]*glowShown(near,cross(b,a),c);
  result.directDiffuse+=color*material.diffuseColor*LTC_Evaluate(n,view,p,mat3(1.),corners);
}

// Brighter surfaces pass more light into their own cavities.
vec3 cavities(vec3 color,float open) {
  vec3 a=2.0404*color-.3324, b=-4.7951*color+.6417, c=2.7552*color+.6903;
  return max(vec3(open),((open*a+b)*open+c)*open);
}

void lightSurface(vec3 p,vec3 flatNormal,vec3 n,float open,PhysicalMaterial material,inout ReflectedLight result) {
  Baked baked=bakedAt(p,flatNormal);
  vec3 view=normalize(cameraPosition-p);
  for(int i=0;i<2;i++) {
    if(baked.shadows[i]>0. && lampColor[i].g>0.) lightFrom(i,baked.shadows[i],p,n,view,material,result);
  }
  #ifdef FAR_SUN
    result.directDiffuse+=sunlight*max(0.,dot(n,airSun))*baked.shadows.b*BRDF_Lambert(material.diffuseColor);
  #endif
  float met=max(0.,dot(n,flatNormal)+dot(baked.slant,vec2(dot(n,baked.u),dot(n,baked.v))));
  result.directDiffuse+=baked.crossed*met*BRDF_Lambert(material.diffuseColor);
  // The stored lean tells how the indirect light changes with the relief.
  float turned=clamp(dot(n,flatNormal)+dot(baked.lean,vec2(dot(n,baked.u),dot(n,baked.v))),0.,2.);
  vec3 lux=baked.bounced*turned;
  // Like Unreal, darken indirect light once more where surfaces meet.
  vec3 shade=cavities(material.diffuseColor,open*baked.corner);
  result.indirectDiffuse+=lux*shade*BRDF_Lambert(material.diffuseColor);
  // At low angles the surface mirrors what stands beyond it.
  vec3 away=reflect(-view,n);
  vec2 along=vec2(dot(away,baked.u),dot(away,baked.v));
  vec2 share=along*along/max(1e-5,dot(along,along));
  float skim=dot(share,vec2(along.x>0. ? baked.skim.x : baked.skim.y,along.y>0. ? baked.skim.z : baked.skim.w));
  vec3 glance=baked.bounced*mix(skim,1.,smoothstep(.2,.8,dot(away,flatNormal)));
  result.indirectSpecular+=glance*shade*RECIPROCAL_PI*EnvironmentBRDF(n,view,material.specularColor,material.specularF90,material.roughness);
}
