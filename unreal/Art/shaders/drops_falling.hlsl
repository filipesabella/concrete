// Drops on their way down a thin column of air. Each one swells where it hangs, lets go, and is
// drawn out by its own speed, as a film camera would see it.
FConcreteNoise Noise;
FConcreteDrops Drops;
const float3 Way = normalize(Position - Camera);
const float2 Flat = Way.xy / max(dot(Way.xy, Way.xy), 0.0001);
const float Reach = dot(Axis.xy - Camera.xy, Flat);
const float3 At = Camera + Way * Reach;
const float2 Side = normalize(float2(-Way.y, Way.x) + 0.000001);
const float Off = dot(At.xy - Axis.xy, Side);
const float Pixel = Reach * 2 * ResolvedView.TanAndInvTanHalfFOV.y * ResolvedView.ViewSizeAndInvSize.w;
const float Now = Seconds - Delay;

float Clear = 1;
float2 Lean = 0;
for (int I = 0; I < 5; ++I)
{
	const int Drop = Drops.Latest(Now) - I;
	const float Age = Now - Drops.Leaves(Drop);
	const float Swollen = saturate(1 + Age / 1.4);
	if (Swollen <= 0) continue;
	const float Size = lerp(0.5, 0.68, Noise.Dice(int2(Drop, 1), 901)) * sqrt(Swollen);
	const float Fallen = Age > 0 ? 0.5 * Drops.Gravity * Age * Age : 0;
	// Half of what it passes while the shutter is open.
	const float Drawn = Age > 0 ? min(Drops.Gravity * Age / 120, 14) : 0;
	const float Middle = Top - Size * 0.6 - Fallen + Drawn;
	const float Shown = max(Size, Pixel * 0.8), Long = Shown + Drawn;
	const float2 In = float2(Off / Shown, sign(At.z - Middle) * max(0, abs(At.z - Middle) - Drawn) / Shown);
	const float Edge = max(Pixel / Shown, 0.08);
	const float Cover = saturate((1 - length(In)) / Edge + 0.5) * min(1, Size / Shown) * lerp(1, 0.7, saturate(Drawn / 6));
	Clear *= 1 - Cover;
	Lean = lerp(Lean, In, Cover);
}
Opacity = (1 - Clear) * 0.9;
clip(Opacity - 0.003);
Lean *= min(1, 0.98 / max(length(Lean), 0.01));
WorldNormal = normalize(float3(Side * Lean.x, Lean.y) - Way * sqrt(1 - dot(Lean, Lean)));
Roughness = 0.08;
return float3(0.8, 0.83, 0.85);
