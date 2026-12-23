#include "Dream.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Raise.h"
#include "World.h"

DEFINE_LOG_CATEGORY_STATIC(LogDream, Log, All);

ADream::ADream() { PrimaryActorTick.bCanEverTick = true; }

void ADream::Begin(uint64 InSeed, int32 Room)
{
	Seed = {InSeed};
	// Held on to, so that no room has to wait for them.
	for (const TCHAR* Name : {TEXT("MI_Boards"), TEXT("MI_UprightBoards"), TEXT("MI_Panels"),
			 TEXT("M_Water"), TEXT("M_FallingWater"), TEXT("M_Sky"),
			 TEXT("M_Rain"), TEXT("M_Sphere"), TEXT("M_Drops")})
	{
		Materials.Add(LoadObject<UMaterialInterface>(
			nullptr, *FString::Printf(TEXT("/Game/Concrete/%s.%s"), Name, Name)));
	}
	JumpTo(Room);
}

void ADream::JumpTo(int32 Room)
{
	Walk = concrete::wander(Seed, FMath::Max(Room, 1) - 1);
	RaiseSurroundings();
}

void ADream::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || !Walk) return;
	if (auto Next = concrete::crossed(*Walk, FromUnreal(Player->GetActorLocation())))
	{
		Walk = std::move(Next);
		RaiseSurroundings();
	}
}

FTransform ADream::Entrance() const
{
	return FTransform(ToUnreal(concrete::entranceHeading(*Walk)),
		ToUnreal(concrete::entrance(*Walk)));
}

double ADream::StairDepth(const FVector& Place) const
{
	return Walk ? concrete::depthInStair(*Walk, FromUnreal(Place)) : 0;
}

std::optional<FTransform> ADream::Viewpoint() const
{
	constexpr double Distance = 480, Body = 40, EyesAboveFloor = 168;
	if (!Walk->space.feature) return std::nullopt;
	const FBox Box = ToUnreal(concrete::apply(concrete::inCentimetres(Walk->here.toWorld),
		concrete::inCentimetres(Walk->space.feature->box)));
	const FVector Middle = Box.GetCenter();
	const double Floor = Entrance().GetLocation().Z;
	const double Reach = Box.GetExtent().Size2D() + 10;
	for (int32 Turn = 0; Turn < 360; Turn += 15)
	{
		const FVector Way = FRotator(0, Turn, 0).Vector();
		const FVector Feet = FVector(Middle.X, Middle.Y, Floor) + Way * Distance;
		const FVector Eyes = Feet + FVector(0, 0, EyesAboveFloor);
		const FVector Near(Middle.X + Way.X * Reach, Middle.Y + Way.Y * Reach, Eyes.Z);
		const bool bBlocked = GetWorld()->SweepTestByChannel(Near, Eyes, FQuat::Identity,
			ECC_Visibility, FCollisionShape::MakeSphere(Body));
		if (!bBlocked) return FTransform((Middle - Eyes).Rotation(), Feet);
	}
	return std::nullopt;
}

TArray<FVector> ADream::Route(bool bClimbing) const
{
	const auto Exit = concrete::wanderingExit(Seed, Room() - 1, Walk->space);
	TArray<FVector> Points;
	for (const concrete::Point& Point : concrete::route(*Walk, Exit, bClimbing))
	{
		Points.Add(ToUnreal(Point));
	}
	return Points;
}

void ADream::RaiseSurroundings()
{
	const double Start = FPlatformTime::Seconds();
	UWorld& World = *GetWorld();
	if (Space.IsValid()) Space->Destroy();
	Space = Raise(World, concrete::apply(concrete::inCentimetres(Walk->here.toWorld),
							 concrete::blocksOf(Walk->space)));

	// The stair underfoot is in both lists, so it stays exactly as it is.
	const std::vector<concrete::Stair> Wanted = concrete::stairsAround(*Walk);
	TArray<FStanding> Next;
	for (const concrete::Stair& Stair : Wanted)
	{
		const FStanding* Kept =
			Stairs.FindByPredicate([&](const FStanding& S) { return S.Stair == Stair; });
		Next.Add(Kept ? *Kept : FStanding{Stair, Raise(World, concrete::blocksOf(Stair))});
	}
	for (const FStanding& Old : Stairs)
	{
		const bool bKept = Next.ContainsByPredicate(
			[&](const FStanding& S) { return S.Actor == Old.Actor; });
		if (!bKept && Old.Actor.IsValid()) Old.Actor->Destroy();
	}
	Stairs = MoveTemp(Next);
	UE_LOG(LogDream, Display, TEXT("Room %d, raised in %.1f ms"), Room(),
		(FPlatformTime::Seconds() - Start) * 1000);
}
