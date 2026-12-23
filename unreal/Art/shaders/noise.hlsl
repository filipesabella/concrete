// Shared by the materials. The same place always gets the same value.
struct FConcreteNoise
{
	float Dice(int2 Cell, int Salt) { return Rand3DPCG16(int3(Cell, Salt)).x / 65535.0; }

	// Soft blobs one unit across, from 0 to 1.
	float Blobs(float2 P, int Salt)
	{
		int2 Cell = floor(P);
		float2 F = P - Cell;
		F = F * F * (3 - 2 * F);
		return lerp(lerp(Dice(Cell, Salt), Dice(Cell + int2(1, 0), Salt), F.x),
			lerp(Dice(Cell + int2(0, 1), Salt), Dice(Cell + int2(1, 1), Salt), F.x), F.y);
	}

	float Clouds(float2 P, int Salt)
	{
		return Blobs(P, Salt) * 0.5 + Blobs(P * 2.03 + 7.1, Salt + 1) * 0.27
			+ Blobs(P * 4.1 + 3.7, Salt + 2) * 0.15 + Blobs(P * 8.3 + 1.3, Salt + 3) * 0.08;
	}

	// How Blobs slopes along x and y.
	float2 Slope(float2 P, int Salt)
	{
		int2 Cell = floor(P);
		float2 F = P - Cell, S = F * F * (3 - 2 * F), D = 6 * F * (1 - F);
		float A = Dice(Cell, Salt), B = Dice(Cell + int2(1, 0), Salt);
		float C = Dice(Cell + int2(0, 1), Salt), E = Dice(Cell + int2(1, 1), Salt);
		return D * float2(lerp(B - A, E - C, S.y), lerp(C - A, E - B, S.x));
	}

	// How still water slopes where rain falls on it: rings that widen and fade. In centimetres.
	float2 Rings(float2 P, float Seconds, float Texel)
	{
		float2 Sum = 0;
		for (int Layer = 0; Layer < 4; ++Layer)
		{
			const float Size = 62 + 17 * Layer, Reach = Size * 0.28;
			const float2 Q = P / Size + Layer * 0.37;
			const int2 Cell = floor(Q);
			const float Turns = Seconds * 0.8 + Dice(Cell, 300 + Layer) * 8, Age = frac(Turns);
			const int Salt = 400 + Layer + 16 * int(floor(Turns));
			const float2 Middle = (float2(Dice(Cell, Salt), Dice(Cell, Salt + 8)) - 0.5) * 0.28;
			const float2 From = (Q - Cell - 0.5 - Middle) * Size;
			const float Away = max(length(From), 0.01), Behind = Away - Age * Reach;
			Sum += From / Away * sin(Behind * 0.95) * exp(-Behind * Behind * 0.05) * (1 - Age)
				* step(Dice(Cell, Salt + 12), 0.4) * 0.6;
		}
		return Sum * saturate(1.6 - Texel / 4);
	}
};
