// Board-marked, stained, chipped concrete. Everything is placed by position in the world,
// in centimetres, so a wall made of several blocks shows no seams.
//
// Scans give the surface close up. This adds what makes a building of it: separate pours,
// joints, tie holes, streaks, rising damp, puddles, cracks and worn edges. Furniture was cast
// in one piece, in a smooth mould, so it gets none of these but the worn edges.
FConcreteNoise Noise;
const float3 Face = normalize(VertexNormal);
const float3 Size = abs(Face);
const bool bPiece = Furniture > 0.5, bUpright = Size.z <= 0.7;
const bool bFloor = Face.z > 0.7 && !bPiece, bCeiling = Face.z < -0.7 && !bPiece;
const bool bWall = bUpright && !bPiece;

// Across and Down follow the texture: u to the right, v downwards.
const float3 Across = bUpright && Size.x > 0.7 ? float3(0, 1, 0) : float3(1, 0, 0);
const float3 Down = bUpright ? float3(0, 0, -1) : float3(0, 1, 0);
const float Above = Position.z - FloorLevel;
// A piece shows one wide board, which runs along its length.
const float2 Local = float2(dot(Position - Center, Across), dot(Position - Center, Down));
const bool bTurned = dot(Half, abs(Across)) > dot(Half, abs(Down)) * 1.2;
const float2 Place = bPiece ? (bTurned ? Local.yx : Local)
	: float2(dot(Position, Across), bUpright ? -Above : Position.y);
// Different walls get different casts.
const int Wall = int(floor((dot(Position, Face) + 7.3) / 360)) * 4 + (bUpright ? (Size.x > 0.7 ? 1 : 2) : 0);

// One pour is one set of formwork, cast on its own day.
const float2 Pour = bFloor ? float2(360, 360) : PourSize.xy;
const int2 Cell = bPiece ? 0 : floor(Place / Pour);
const float2 In = Place - Cell * Pour;
// Upright boards run on through every pour above and below.
const int2 Boards = int2(Cell.x, !bFloor && Upright > 0.5 ? 0 : Cell.y);
const float2 Dice = float2(Noise.Dice(Boards, Wall), Noise.Dice(Cell, Wall + 1000003));
const float ToneDice = Noise.Dice(Cell, Wall + 2000003);
const float Flip = Noise.Dice(Boards, Wall + 3000017) < 0.5 || (!bFloor && ScanGrid.x > 0) ? 1 : -1;

const float Extent = bFloor ? FloorSize : ScanSize;
const float2 Slope1 = ddx(Place) / Extent, Slope2 = ddy(Place) / Extent;
const float2 Shift = bPiece ? float2(0.295, Noise.Dice(int2(floor(Center.xy / 10)), Wall))
	: bFloor || ScanGrid.x == 0 ? Dice
	: ScanStart.xy + floor(Dice / max(ScanGrid.xy, 0.001)) * ScanGrid.xy;
const float2 Uv = In / Extent * float2(Flip, 1) + Shift;
const float2 Dx = Slope1 * float2(Flip, 1), Dy = Slope2 * float2(Flip, 1);

float3 Color, Surface;
float2 Bump;
if (bFloor)
{
	Color = Texture2DSampleGrad(FloorColor, FloorColorSampler, Uv, Dx, Dy).rgb;
	Surface = Texture2DSampleGrad(FloorSurface, FloorSurfaceSampler, Uv, Dx, Dy).rgb;
	Bump = (Texture2DSampleGrad(FloorNormal, FloorNormalSampler, Uv, Dx, Dy).rg * 2 - 1) * 0.45;
}
else
{
	Color = Texture2DSampleGrad(WallColor, WallColorSampler, Uv, Dx, Dy).rgb;
	Color *= pow(max(dot(Color, 1 / 3.0), 0.01) / 0.27, (bPiece ? lerp(0.55, 1.05, Outside) : WallContrast) - 1);
	Surface = Texture2DSampleGrad(WallSurface, WallSurfaceSampler, Uv, Dx, Dy).rgb;
	Bump = (Texture2DSampleGrad(WallNormal, WallNormalSampler, Uv, Dx, Dy).rg * 2 - 1) * 1.2;

	// The scan's pits come back in every pour. Most were filled; some patches stayed rough.
	const float Pitted = smoothstep(0.58, 0.74, Noise.Clouds(Place / 210, Wall + 5));
	const float Filled = (ScanGrid.x > 0 || (bPiece && Outside > 0.5) ? 0 : 1 - Pitted) * smoothstep(0.92, 0.7, Surface.r);
	const float2 Broad = 7 / Extent;
	const float3 Mortar = Texture2DSampleGrad(
		WallColor, WallColorSampler, Uv, float2(Broad.x, 0), float2(0, Broad.y)).rgb;
	Color = lerp(Color, Mortar, Filled * 0.85);
	Surface.r = lerp(Surface.r, 1, Filled * 0.85);
	Bump *= 1 - 0.75 * Filled;
}
Bump.x *= Flip;
float Rough = bFloor ? 0.34 + Surface.g * 0.3 : 0.55 + Surface.g * 0.4;
float Open = Surface.r;

// Tone: by lifts that run the length of a wall, a little by pour, then in clouds.
const float LiftDice = Noise.Dice(int2(0, Cell.y), Wall + 4000037);
const float Large = Noise.Clouds(Place / 520, Wall + 11), Small = Noise.Clouds(Place / 95, Wall + 23);
const float Blotch = bFloor ? 0.25 : 0.55;
Color *= lerp(0.94, 1.05, ToneDice) * (1 + Blotch * ((Large - 0.5) * 0.56 + (Small - 0.5) * 0.28));
// Nothing grazes a piece under a gray sky, so there its tone has to show the concrete.
if (bPiece)
{
	const float Mottle = Noise.Clouds(Local / 16, Wall + 73) - 0.5, Fine = Noise.Clouds(Local / 4.5, Wall + 79) - 0.5;
	Color *= 1 + Outside * (Mottle * 0.36 + Fine * 0.2);
	Rough += Outside * Mottle * 0.25;
}
Color *= bFloor ? 0.7 : bPiece ? 0.62 : lerp(0.9, 1.07, LiftDice);
Color *= lerp(float3(1.02, 1, 0.965), float3(0.985, 1, 1.02), Dice.x);
Rough += (Small - 0.5) * (bFloor ? 0.05 : 0.14);

// Formwork gave way a little under the weight, which shows when light grazes the wall.
if (!bFloor && !bPiece) Bump -= Noise.Slope(Place / 130, Wall + 13) * 0.012;
if (bFloor)
{
	// Swept clean: barely worn, and cracked where it settled.
	const float Wear = Noise.Clouds(Place / 170 + Large * 1.5, Wall + 19);
	Color *= lerp(0.96, 1.03, smoothstep(0.25, 0.75, Wear));
	Rough += (Wear - 0.5) * 0.1;
	const float Field = Noise.Clouds(Place / 420 + (Small - 0.5) * 0.12, Wall + 29);
	const float Pixels = 0.16 / max(max(fwidth(Place.x), fwidth(Place.y)), 0.001);
	const float Line = saturate(Pixels + 0.5 - abs(Field - 0.5) / max(fwidth(Field), 0.00001)) * min(1, Pixels * 1.5);
	const float Crack = Line * smoothstep(0.5, 0.62, Noise.Blobs(Place / 240, Wall + 31));
	Color *= 1 - 0.6 * Crack;
	Open *= 1 - 0.6 * Crack;
}

// Joints between pours. The fine wobble is grout that leaked and broke off.
const float Wobble = (Noise.Blobs(Place / 6, Wall + 31) - 0.5) * (bFloor ? 0.1 : 0.7);
const float2 Edge = min(In, Pour - In) + Wobble;
const float JointWidth = bFloor ? 0.35 : 0.55;
const float Fade = 1 / max(1, max(fwidth(Place.x), fwidth(Place.y)) / JointWidth);
const float2 Joint = bPiece ? 0 : saturate(1.6 - Edge / JointWidth) * Fade;
const float Groove = max(Joint.x, Joint.y);
Bump += Joint * (1 - 2 * step(Pour * 0.5, In)) * 0.5;
Open *= 1 - 0.75 * Groove;
Color *= 1 - 0.5 * Groove;
if (!bFloor && !bPiece)
{
	// Water ran out here while the concrete was wet, which left a dark, uneven band.
	const float Bleed = Noise.Clouds(float2(Place.x / 40, Cell.y * 7.3), Wall + 37);
	Color *= 1 - 0.18 * Bleed * exp(-min(In.y, Pour.y - In.y) / (3 + 14 * Bleed));
}

// The ties that held the formwork together left a grid of holes, two by two in every pour.
// Most were plugged a little below the surface. The others rust.
if (bWall && ScanGrid.x == 0)
{
	const float2 Apart = Pour * 0.5;
	const int2 Tie = floor(Place / Apart);
	const float2 From = Place - (Tie + 0.5) * Apart;
	const float Radius = 1.5, Away = length(From);
	const float Pixel = max(max(fwidth(Place.x), fwidth(Place.y)), 0.01);
	const float Shown = saturate(2 * Radius / Pixel);
	const float Inside = saturate((Radius - Away) / Pixel + 0.5) * Shown;
	const float Rim = saturate(1 - abs(Away - Radius) / max(0.3, Pixel)) * Shown;
	const float TieDice = Noise.Dice(Tie, Wall + 5000011);
	const bool bPlugged = TieDice < 0.7;
	// The upper lip keeps the light out.
	const float Lip = smoothstep(-0.2, 1, -From.y / Radius) * (bPlugged ? 0.35 : 0.6);
	Color *= lerp(1, (bPlugged ? lerp(0.72, 1.05, TieDice / 0.7) : 0.3) * (1 - Lip), Inside);
	Bump = lerp(Bump, 0, Inside * 0.8) + From / max(Away, 0.1) * Rim * 0.55;
	Open *= 1 - Inside * (bPlugged ? 0.3 : 0.85);
	const float Trail = (From.y > 0 ? exp(-From.y / (8 + 50 * frac(TieDice * 7))) : 0)
		* smoothstep(1.7, 0.2, abs(From.x + (Noise.Blobs(Place / 9, Wall + 67) - 0.5) * 1.2)) * Shown;
	Color *= lerp(1, bPlugged ? float3(0.8, 0.79, 0.77) : float3(0.62, 0.5, 0.4), Trail * (1 - Inside) * lerp(0.5, 1, Damp));
}

// Faint, thin streaks run down from joints, and from the tops of things.
const bool bEdged = Block.x > 0.5;
if (bWall)
{
	const float Lean = Noise.Blobs(float2(Place.x / 30, Place.y / 90), Wall + 41) * 0.5;
	const float Thin = Noise.Blobs(float2(Place.x / 5 + Lean, Place.y / 700), Wall + 43);
	const float Wide = Noise.Blobs(float2(Place.x / 38 + Lean * 0.4, Cell.y), Wall + 47);
	const float Streak = smoothstep(0.45, 1, Thin * 0.85 + Wide * 0.3);
	const float FromJoint = exp(-In.y / (30 + 70 * Wide));
	const float FromTop = bEdged ? exp(-max(0, Center.z + Half.z - Position.z) / 160) : 0;
	const float Stain = Streak * saturate(FromJoint * 0.8 + FromTop) * lerp(0.35, 1, Damp);
	Color *= lerp(1, float3(0.7, 0.69, 0.67), saturate(Stain * lerp(0.7, 1, Outside)));
	// Lime that seeped out and dried white.
	const float Lime = smoothstep(0.8, 0.95, Noise.Blobs(float2(Place.x / 17, Cell.y * 3.1), Wall + 53));
	Color = lerp(Color, 0.42, Lime * Thin * FromJoint * 0.2 * lerp(0.4, 1, Damp));
}

// Damp rises from the floor, and holds everything below it. Rain wets all it reaches.
const bool bDry = all(Position > ShelterMin - float3(0, 0, 100000)) && all(Position < ShelterMax - float3(0, 0, 1));
const float Falling = bDry ? 0 : Rain;
float Wet = Falling * (bFloor ? 0.85 : bPiece ? lerp(0.35, 0.75, saturate(Face.z)) : bWall ? lerp(0.1, 0.5, Large) : 0);
if (bWall)
{
	const float Reach = Damp * (25 + 150 * Noise.Clouds(float2(Place.x / 170, 0), Wall + 59));
	Wet = max(Wet, Damp * saturate((Reach - Above) / 45 + (Small - 0.5)) * (Above > -20 ? 1 : 0));
	if (bRoom && Above < -20) Wet = 0.9;
}
float Puddle = 0;
if (bFloor)
{
	const float Lie = Noise.Clouds(Place / 330, Wall + 61) + (Surface.b - 0.5) * 0.05;
	const float Most = lerp(lerp(lerp(1, 0.6, Damp), 0.52, Outside), 0.47, Falling);
	Puddle = smoothstep(Most, Most + 0.035, Lie) * (bRoom ? 1 : 0);
	Wet = max(Wet, smoothstep(Most - 0.12, Most + 0.02, Lie) * (bRoom ? 1 : 0));
}
Color *= lerp(1, bFloor ? float3(0.7, 0.695, 0.685) : float3(0.62, 0.615, 0.605), Wet);
Rough = lerp(Rough, Rough * 0.6, Wet);
Rough = lerp(Rough, 0.04, Puddle);
Bump *= 1 - 0.97 * Puddle;
if (Falling * Puddle > 0)
{
	Bump += Noise.Rings(Position.xy, Seconds, max(fwidth(Position.x), fwidth(Position.y))) * 0.3 * Puddle;
}

if (bPiece && bTurned) Bump = Bump.yx;
float3 Out = normalize(Across * Bump.x + Down * Bump.y + Face * sqrt(saturate(1 - dot(Bump, Bump))));

// Cast edges are bevelled, and get knocked about. Block.x: 0 none, 1 the top ones, 2 all.
if (bEdged)
{
	const float3 From = Position - Center;
	const float3 Left = Half - abs(From);
	const float Chip = Noise.Clouds((Position.xy + Position.z) / 7, 71);
	const float Width = (1.6 + 3.5 * smoothstep(0.66, 0.86, Chip)) * (bPiece ? 0.5 : 1);
	const float Soft = max(0.5, max(fwidth(Position.x), max(fwidth(Position.y), fwidth(Position.z))));
	float3 Worn = saturate((Width - Left) / Soft) * (1 - step(0.5, Size));
	if (Block.x < 1.5 && bWall) Worn *= float3(0, 0, From.z > 0 ? 1 : 0);
	if (bCeiling && Block.x < 1.5) Worn = 0;
	const float Any = max(Worn.x, max(Worn.y, Worn.z));
	Out = normalize(Out + Worn * sign(From) * 0.7);
	Color *= 1 + Any * 0.12 * (1 - Wet);
	Rough = lerp(Rough, 0.85, Any * 0.7);
}

Roughness = saturate(Rough);
WorldNormal = Out;
Occlusion = saturate(Open);
return saturate(Color);
