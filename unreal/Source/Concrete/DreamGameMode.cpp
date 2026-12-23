#include "DreamGameMode.h"

#include "Dream.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Walker.h"

namespace
{
// Without a limit, frames are made faster than they can be handed to the GPU, and the picture
// freezes for up to a second while the queue drains. The engine resets this in config files.
constexpr float MaxFramesPerSecond = 120;
} // namespace

ADreamGameMode::ADreamGameMode()
{
	DefaultPawnClass = AWalker::StaticClass();
	HUDClass = nullptr;
}

ADream& ADreamGameMode::Dream()
{
	if (!Current)
	{
		uint64 Seed = 42;
		int32 Room = 1;
		FParse::Value(FCommandLine::Get(), TEXT("-Dream="), Seed);
		FParse::Value(FCommandLine::Get(), TEXT("-Room="), Room);
		Current = GetWorld()->SpawnActor<ADream>();
		Current->Begin(Seed, Room);
	}
	return *Current;
}

APawn* ADreamGameMode::SpawnDefaultPawnFor_Implementation(AController*, AActor*)
{
	GEngine->SetMaxFPS(MaxFramesPerSecond);
	FTransform Start = Dream().Entrance();
	Start.AddToTranslation({0, 0, AWalker::HalfHeight + 2});
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWalker* Walker = GetWorld()->SpawnActor<AWalker>(DefaultPawnClass, Start, Parameters);
	Walker->Dream = Current;
	return Walker;
}

// Face into the room, not wherever the empty map's start points.
void ADreamGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator&)
{
	Super::FinishRestartPlayer(NewPlayer, Dream().Entrance().Rotator());
}
