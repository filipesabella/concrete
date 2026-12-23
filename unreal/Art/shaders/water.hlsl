// Still water indoors, hardly touched; a slow sea far below in the open.
FConcreteNoise Noise;
const float2 P = Position.xy;
const bool bSea = bRoom && Position.z < FloorLevel - 300;
const float Texel = max(fwidth(P.x), fwidth(P.y));
float2 Tilt;
if (bSea)
{
	Tilt = Noise.Slope(P / 900 + Seconds * float2(0.05, 0.03), 1) * 0.05 * saturate(1.5 - Texel / 450)
		+ Noise.Slope(P / 260 + Seconds * float2(-0.06, 0.11), 2) * 0.06 * saturate(1.5 - Texel / 130)
		+ Noise.Slope(P / 70 + Seconds * float2(0.16, 0.1), 3) * 0.05 * saturate(1.5 - Texel / 35);
}
else
{
	Tilt = Noise.Slope(P / 120 + Seconds * float2(0.05, 0.08), 4) * 0.006
		+ Noise.Slope(P / 34 + Seconds * float2(-0.12, 0.07), 5) * 0.004 * saturate(1.5 - Texel / 17);
}
const bool bDry = all(Position > ShelterMin - float3(0, 0, 100000)) && all(Position < ShelterMax);
if (Rain > 0 && !bDry) Tilt += Noise.Rings(P, Seconds, Texel) * 0.3;
if (Dripping > 0)
{
	FConcreteDrops Drops;
	Tilt += Drops.Rings(P - Drip.xy, Seconds - Drip.z, Texel) * 0.16;
}
WorldNormal = VertexNormal.z > 0.7 ? normalize(float3(-Tilt, 1)) : VertexNormal;
// From afar, the rings only blur what the water mirrors.
Roughness = bSea ? lerp(0.1, 0.3, saturate(Texel / 200)) : 0.02;
Roughness += Rain * (bDry ? 0 : 0.1 * saturate(Texel / 4 - 0.6));
return bSea ? float3(0.012, 0.016, 0.018) : float3(0.008, 0.011, 0.011);
