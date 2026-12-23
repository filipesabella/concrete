// A closed gray sky, or the first light under it. In nits.
FConcreteNoise Noise;
const float3 Way = normalize(Position - Center);
const float Up = saturate(Way.z);
const float2 Flat = Way.xy / (Up + 0.18);
const float Drift = Seconds * 0.004;
const float Bank = Noise.Clouds(Flat * 1.3 + Drift, 1), Wisp = Noise.Clouds(Flat * 4 + Drift * 1.7, 9);
const float Cover = lerp(1, lerp(0.62, 1.3, Bank) * lerp(0.86, 1.14, Wisp), smoothstep(0, 0.16, Up));
// Overcast skies are brightest overhead.
const float3 Gray = float3(0.93, 0.98, 1.06) * lerp(0.62, 1.25, pow(Up, 0.7)) * Cover;

const float Facing = saturate(dot(normalize(Way.xy + 1e-5), normalize(Sun.xy + 1e-5)) * 0.5 + 0.5);
const float Low = exp(-Up * 5);
const float3 Night = float3(0.3, 0.38, 0.52) * lerp(1, 0.7, Up);
const float3 Glow = lerp(float3(0.5, 0.42, 0.44), float3(2.6, 1.35, 0.62), pow(Facing, 3));
const float Lit = smoothstep(0.35, 0.8, Bank) * exp(-Up * 1.8) * pow(Facing, 2);
const float3 First = lerp(Night * lerp(0.8, 1.15, Bank), Glow, Low) + float3(1.1, 0.5, 0.3) * Lit;
return lerp(Gray, First, Dawn) * Nits;
