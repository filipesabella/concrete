// A thin sheet: strands that stretch as they fall, with gaps between them.
FConcreteNoise Noise;
const float Along = abs(VertexNormal.x) > 0.7 ? Position.y : Position.x;
const float Fall = Position.z + Seconds * 420;
const float Sway = Noise.Blobs(float2(Along / 25, Fall / 300), 1) * 1.5;
const float Fine = Noise.Blobs(float2(Along / 1.6 + Sway, Fall / 70), 2);
const float Broad = Noise.Blobs(float2(Along / 11 + Sway * 0.3, Fall / 210), 3);
const float Foam = smoothstep(0.35, 0.85, Fine * 0.55 + Broad * 0.5);
Opacity = lerp(0.12, 0.8, Foam);
Roughness = lerp(0.08, 0.5, Foam);
WorldNormal = normalize(VertexNormal
	+ (Fine - 0.5) * 0.5 * (abs(VertexNormal.x) > 0.7 ? float3(0, 1, 0) : float3(1, 0, 0)));
return lerp(0.08, 0.7, Foam);
