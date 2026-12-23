// Drops that leave one after another, not quite evenly. What they fall on, and what they
// drip off, reads the same clock, each a little later.
struct FConcreteDrops
{
	static const float Period = 2.2, Gravity = 981;

	int Latest(float Seconds) { return int(floor(Seconds / Period)) + 1; }
	float Leaves(int Drop)
	{
		FConcreteNoise Noise;
		return (Drop + 0.6 * Noise.Dice(int2(Drop, 0), 900)) * Period;
	}

	// How still water slopes where they land on it, From the place where they do.
	float2 Rings(float2 From, float Seconds, float Texel)
	{
		const float Away = max(length(From), 0.01);
		float Sum = 0;
		for (int I = 0; I < 4; ++I)
		{
			const float Age = Seconds - Leaves(Latest(Seconds) - I);
			if (Age <= 0) continue;
			const float Behind = Away - Age * 34;
			Sum += sin(Behind * 0.62) * exp(-Behind * Behind * 0.008 / (1 + Age))
				* exp(-Age * 0.85) * saturate(Age * 8) / sqrt(1 + Away / 25);
		}
		return From / Away * Sum * saturate(1.6 - Texel / 5);
	}
};
