// A sphere cast in two halves, in a smooth mould: even, a little clouded, with pinholes and
// a hairline where the halves met. Rain wets it from above. Where water drips on it, a film
// spreads from the top, parts into rivulets that follow it round, and gathers underneath.
FConcreteNoise Noise;
FConcreteDrops Drops;
const float3 Out = normalize(Position - Center);
const float3 Place = Out * Radius;
const float Texel = max(length(ddx(Place)), length(ddy(Place)));

// Scans from three sides, blended where they meet.
const float Extent = 230;
float3 Share = pow(abs(Out), 6);
Share /= Share.x + Share.y + Share.z;
const float3 P = Place / Extent + float3(0.13, 0.57, 0.31) + Lot;
const float3 Px = ddx(Place) / Extent, Py = ddy(Place) / Extent;
#define SIDES(Map) (Texture2DSampleGrad(Map, Map##Sampler, P.yz, Px.yz, Py.yz).rgb * Share.x \
	+ Texture2DSampleGrad(Map, Map##Sampler, P.xz + 0.37, Px.xz, Py.xz).rgb * Share.y \
	+ Texture2DSampleGrad(Map, Map##Sampler, P.xy + 0.71, Px.xy, Py.xy).rgb * Share.z)
float3 Color = SIDES(FloorColor);
const float3 Surface = SIDES(FloorSurface);
const float2 BumpX = Texture2DSampleGrad(FloorNormal, FloorNormalSampler, P.yz, Px.yz, Py.yz).rg * 2 - 1;
const float2 BumpY = Texture2DSampleGrad(FloorNormal, FloorNormalSampler, P.xz + 0.37, Px.xz, Py.xz).rg * 2 - 1;
const float2 BumpZ = Texture2DSampleGrad(FloorNormal, FloorNormalSampler, P.xy + 0.71, Px.xy, Py.xy).rg * 2 - 1;
float3 Bump = (float3(0, BumpX) * Share.x + float3(BumpY.x, 0, BumpY.y) * Share.y + float3(BumpZ, 0) * Share.z) * 0.5;
#undef SIDES

// Clouds from three sides too.
#define CLOUDS(Size, Salt) (Noise.Clouds(Place.yz / (Size) + Lot * 9, Salt) * Share.x \
	+ Noise.Clouds(Place.xz / (Size) + Lot * 9, (Salt) + 40) * Share.y \
	+ Noise.Clouds(Place.xy / (Size) + Lot * 9, (Salt) + 80) * Share.z)
const float Large = CLOUDS(150, 501), Small = CLOUDS(26, 509);
#undef CLOUDS
Color *= 0.78 * (1 + (Large - 0.5) * 0.5 + (Small - 0.5) * 0.22);
float Rough = 0.55 + Surface.g * 0.3 + (Small - 0.5) * 0.15;
float Open = Surface.r;

// Down along the surface, from the top; and round it, without a seam.
const float Polar = acos(clamp(Out.z, -1, 1)), Along = Polar * Radius;
const float Flat = max(length(Out.xy), 0.001);
const float2 Round = Out.xy / Flat;
const float3 Down = float3(Round * Out.z, -Flat);
const float3 Beside = float3(-Round.y, Round.x, 0);

// The halves are a different cast, and met here.
const float Line = 0.35, Shown = max(Line, Texel);
const float Joint = saturate(1.5 - abs(Place.z + (Noise.Blobs(Round * 14, 521) - 0.5) * 0.5) / Shown) * Line / Shown;
Color *= Out.z > 0 ? 1.02 : 0.97;
Color *= 1 - 0.4 * Joint;
Open *= 1 - 0.6 * Joint;

// Dust and old water have run down it from the top.
const float Streak = Noise.Blobs(Round * 9 + Along / 400, 523) * 0.6 + Noise.Blobs(Round * 23, 525) * 0.4;
Color *= 1 - 0.16 * smoothstep(0.45, 0.85, Streak) * smoothstep(0.35, 1.3, Polar) * smoothstep(2.9, 1.9, Polar);

const bool bDry = all(Position > ShelterMin - float3(0, 0, 100000)) && all(Position < ShelterMax);
float Wet = bDry ? 0 : Rain * saturate(lerp(0.15, 0.95, smoothstep(-0.5, 0.5, Out.z)) + (Streak - 0.5) * 0.6);
float Film = Wet * 0.4;
if (Dripping > 0)
{
	const float Pace = 55, Now = Seconds - Landing;
	// Rivulets lean this way and that, some wide, some thin, and leave whole sides dry.
	const float2 Lean = float2(Noise.Clouds(Round * 2.3 + Along / 31, 531), Noise.Clouds(Round * 2.3 - Along / 37 + 5, 533)) - 0.5;
	const float2 Lane = Round * 3.7 + Lean * 1.15 + 11 + Lot * 7;
	const float Lanes = Noise.Blobs(Lane, 535) * 0.78 + Noise.Blobs(Round * 13 + Lean * 2.5 + 23, 537) * 0.22;
	const float Least = lerp(0.6, 0.8, Noise.Blobs(Round * 1.7 + Along / 160 + 3, 539));
	const float Cap = 1 - smoothstep(0.38, 0.5, Polar + (Lanes - 0.5) * -1.3 + (Small - 0.5) * 0.5);
	const float Foot = smoothstep(2.6, 2.8, Polar + (Lanes - 0.5) * 0.9);
	const float Rivulet = smoothstep(Least, Least + 0.035, Lanes + 0.16 * smoothstep(1.1, 0.4, Polar));
	Film = saturate(max(max(Cap, Foot), Rivulet));
	// Beside the running water, the concrete has drunk it.
	const float Drunk = Lanes + 0.1 * smoothstep(1.2, 0.5, Polar) + 0.2 * smoothstep(2, 2.8, Polar) + (Small - 0.5) * 0.3;
	Wet = saturate(max(Film, smoothstep(Least - 0.13, Least - 0.04, Drunk) * 0.7));

	// Every drop sends rings over the cap, and then a swell down the rivulets.
	float Ripple = 0, Swell = 0;
	for (int I = 0; I < 6; ++I)
	{
		const float Age = Now - Drops.Leaves(Drops.Latest(Now) - I);
		if (Age <= 0) continue;
		const float Behind = Along - Age * Pace;
		Ripple += sin(Behind * 0.8) * exp(-Behind * Behind * 0.012) * exp(-Age * 1.1) * saturate(Age * 10);
		Swell += -Behind / 9 * exp(-Behind * Behind / 160) * saturate(Age * 2);
	}
	const float Clearly = saturate(1.6 - Texel / 4);
	const float2 Steep = Noise.Slope(Lane, 535);
	const float Rim = Steep.x * Round.y - Steep.y * Round.x;
	Bump *= 1 - 0.9 * Film;
	Bump += Down * Film * Clearly * (Ripple * 0.3 + Swell * 0.16 * Rivulet)
		+ Beside * Rim * 0.3 * Rivulet * (1 - Cap) * (1 - Foot)
		+ Down * (Noise.Slope(float2(Along / 7 - Seconds * 1.6, dot(Round, float2(5, 3))), 541).x) * 0.03 * Film * Clearly;
}
Color *= lerp(1, float3(0.6, 0.595, 0.585), Wet);
Rough = lerp(Rough, Rough * 0.75, Wet);
Rough = lerp(Rough, 0.05, Film * (Dripping > 0 ? 1 : 0.6));
WorldNormal = normalize(Out + Bump - Out * dot(Bump, Out));
Roughness = saturate(Rough);
Occlusion = saturate(Open);
return saturate(Color);
