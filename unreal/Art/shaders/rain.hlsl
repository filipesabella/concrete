// A drizzle, seen from inside a box around the room. Every pixel looks along its ray through a
// few cylinders around the camera, each with drops falling down it, and keeps what is out
// in the open: within the room, or beyond a wall that the ray passes over. Never in a stair.
FConcreteNoise Noise;
Opacity = 0;
if (Parameters.TwoSidedSign > 0) return 0;

const float3 Ray = Position - Camera;
const float3 Way = normalize(Ray);
const float Solid = SceneDepth * length(Ray) / PixelDepth;

const float2 Safe = Way.xy + step(abs(Way.xy), 0.00001) * 0.00002;
const float2 One = (RoomMin.xy - Camera.xy) / Safe, Other = (RoomMax.xy - Camera.xy) / Safe;
const float2 First = min(One, Other), Then = max(One, Other);
const float Enter = max(0, max(First.x, First.y)), Exit = min(Then.x, Then.y);
if (Exit <= Enter || Solid <= Enter) return 0;
const float2 Tops = float2(Way.x > 0 ? WallsAhead.x : WallsBehind.x, Way.y > 0 ? WallsAhead.y : WallsBehind.y);
const bool bOver = Camera.z + Way.z * Exit > (Then.x < Then.y ? Tops.x : Tops.y);
const float Last = bOver ? Solid : min(Solid, Exit);

const float Tau = 6.2831853;
const float Turn = atan2(Way.y, Way.x) / Tau + 0.5;
const float Flat = max(length(Way.xy), 0.02);
const float PixelAngle = 2 * ResolvedView.TanAndInvTanHalfFOV.y * ResolvedView.ViewSizeAndInvSize.w;
float Clear = 1, Radius = 140;
for (int Layer = 0; Layer < 8; ++Layer, Radius *= 1.6)
{
	const float Away = Radius / Flat;
	const float3 At = Camera + Way * Away;
	const bool bDry = all(At > ShelterMin - float3(0, 0, 100000)) && all(At < ShelterMax);
	if (Away < Enter || Away > Last || bDry) continue;

	const float Columns = round(Tau * Radius / (6 + Radius * 0.008));
	const float Width = Tau * Radius / Columns;
	const int Column = floor(Turn * Columns);
	const float Pace = Noise.Dice(int2(Column, Layer), 1);
	const float Height = 105;
	const float Down = (At.z + Seconds * lerp(200, 280, Pace)) / Height + Pace * 17;
	const int2 Drop = int2(Column, floor(Down));
	const float Side = (Noise.Dice(Drop, 100 + Layer) - 0.5) * 0.8;
	const float Size = Noise.Dice(Drop, 200 + Layer);

	// Thinner than a pixel, a drop covers only part of it.
	const float Pixel = Away * PixelAngle;
	const float Thick = lerp(0.04, 0.09, Size), Shown = max(Thick, Pixel * 1.3);
	const float Off = abs(frac(Turn * Columns) - 0.5 - Side) * Width;
	const float Across = saturate(1.5 - Off / (Shown * 0.5)) * Thick / Shown;
	const float Length = lerp(0.04, 0.08, Size);
	const float Along = smoothstep(0, 0.5, 1 - abs(frac(Down) - 0.5) / Length);
	Clear *= 1 - Across * Along * step(Size, 0.65) * 0.34;
}
Opacity = 1 - Clear;
return float3(0.93, 0.98, 1.06) * Nits;
