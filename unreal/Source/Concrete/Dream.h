#pragma once

#include <optional>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "walk.hpp"

#include "Dream.generated.h"

// Keeps one space and its stairs standing around the player, and swaps the space when the
// player passes the middle of a stair.
UCLASS()
class ADream : public AActor
{
	GENERATED_BODY()

public:
	ADream();

	// Starts at the given room, counted from 1, along the walk that previews draw.
	void Begin(uint64 Seed, int32 Room);
	void JumpTo(int32 Room);
	virtual void Tick(float DeltaSeconds) override;

	FTransform Entrance() const;
	// How far into a stair a place is, in centimetres from its nearer door. 0 in a room.
	double StairDepth(const FVector& Place) const;
	// Where to stand to see what stands or hangs in the room.
	std::optional<FTransform> Viewpoint() const;
	int32 Room() const { return static_cast<int32>(Walk->behind.size()) + 1; }

	// Floor points from here to the middle of the stair that previews take.
	// Climbing, it goes by the top of every flight of steps in the room first.
	TArray<FVector> Route(bool bClimbing = false) const;

private:
	struct FStanding
	{
		concrete::Stair Stair;
		TWeakObjectPtr<AActor> Actor;
	};

	void RaiseSurroundings();

	concrete::Seed Seed;
	std::optional<concrete::Walk> Walk;
	TWeakObjectPtr<AActor> Space;
	TArray<FStanding> Stairs;

	UPROPERTY()
	TArray<TObjectPtr<class UMaterialInterface>> Materials;
};
