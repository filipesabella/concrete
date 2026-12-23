#pragma once
// Crossing over to Unreal: x and y swap, because it is left-handed. North becomes X.

#include "CoreMinimal.h"

#include "walk.hpp"

inline FVector ToUnreal(const concrete::Point& P) { return {P.y, P.x, P.z}; }
inline FVector ToUnreal(const concrete::Vec& V)
{
	return {double(V.y), double(V.x), double(V.z)};
}
inline FBox ToUnreal(const concrete::Box& B) { return {ToUnreal(B.min), ToUnreal(B.max)}; }
inline concrete::Point FromUnreal(const FVector& V) { return {V.Y, V.X, V.Z}; }

// Headings and yaw both turn clockwise seen from above, and both start at north.
inline FRotator ToUnreal(concrete::Heading H) { return {0, 90.0 * static_cast<int>(H), 0}; }
