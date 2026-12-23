#include "Raise.h"

#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World.h"

namespace
{
// A strength of 100 means this much light.
constexpr float PanelNits = 1000;
constexpr float LampCandelas = 1000;
constexpr float LampNits = 3000;
constexpr float LightReach = 10000;
constexpr float SkyNits = 40;
constexpr float RainNits = 32;
constexpr float DawnNits = 14;
constexpr float SunLux = 90;

template <class T>
T& Attach(AActor& Actor)
{
	T* Component = NewObject<T>(&Actor);
	Component->SetupAttachment(Actor.GetRootComponent());
	Actor.AddInstanceComponent(Component);
	return *Component;
}

UMaterialInstanceDynamic* MaterialFrom(const TCHAR* Path, UObject* Outer)
{
	return UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, Path), Outer);
}

UStaticMesh* Cube()
{
	return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
}

const TCHAR* PathOf(concrete::Formwork Formwork)
{
	switch (Formwork)
	{
	case concrete::Formwork::uprightBoards:
		return TEXT("/Game/Concrete/MI_UprightBoards.MI_UprightBoards");
	case concrete::Formwork::panels:
		return TEXT("/Game/Concrete/MI_Panels.MI_Panels");
	default:
		return TEXT("/Game/Concrete/MI_Boards.MI_Boards");
	}
}

UMaterialInstanceDynamic* MaterialOf(
	concrete::Finish Finish, const concrete::Blocks& Blocks, UObject* Outer)
{
	switch (Finish)
	{
	case concrete::Finish::furniture:
		return MaterialFrom(PathOf(concrete::Formwork::uprightBoards), Outer);
	case concrete::Finish::water:
		return MaterialFrom(TEXT("/Game/Concrete/M_Water.M_Water"), Outer);
	case concrete::Finish::fallingWater:
		return MaterialFrom(TEXT("/Game/Concrete/M_FallingWater.M_FallingWater"), Outer);
	case concrete::Finish::object:
	case concrete::Finish::canvas:
	{
		const float Gray = Finish == concrete::Finish::canvas ? 0.015f : 0.12f;
		UMaterialInstanceDynamic* Material = MaterialFrom(
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"), Outer);
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Gray, Gray, Gray));
		Material->SetScalarParameterValue(TEXT("Roughness"), 0.7f);
		return Material;
	}
	default:
		return MaterialFrom(PathOf(Blocks.casting.formwork), Outer);
	}
}

// The course of a drop from the ceiling, in seconds after it lets go.
struct FCourse
{
	double Lands, LeavesBelow, ReachesWater;
};

FCourse CourseOf(const concrete::Ball& Ball)
{
	// As in the shaders: how fast things fall, and how fast water runs over the ball.
	constexpr double Gravity = 981, Pace = 55;
	const auto Fall = [&](double Height) { return FMath::Sqrt(2 * Height / Gravity); };
	const double Lands = Fall(Ball.dripping->from - Ball.centre.z - Ball.radius);
	const double Leaves = Lands + UE_DOUBLE_PI * Ball.radius / Pace;
	return {Lands, Leaves, Leaves + Fall(Ball.centre.z - Ball.radius - Ball.dripping->water)};
}

void SetBox(UMaterialInstanceDynamic& Material, const FString& Name, const FBox& Box)
{
	Material.SetVectorParameterValue(FName(Name + TEXT("Min")), FLinearColor(Box.Min));
	Material.SetVectorParameterValue(FName(Name + TEXT("Max")), FLinearColor(Box.Max));
}

// What the concrete shader needs to know about a block: its bevelled edges, and where it is.
TArray<float> ShapeOf(const concrete::Block& Block)
{
	const FBox Box = ToUnreal(Block.box);
	const FVector Center = Box.GetCenter(), Half = Box.GetExtent();
	return {float(static_cast<int>(Block.chamfer)), 0, 0, float(Center.X), float(Center.Y),
		float(Center.Z), float(Half.X), float(Half.Y), float(Half.Z)};
}

FTransform Filling(const FBox& Box)
{
	constexpr double CubeSize = 100;
	return FTransform(FQuat::Identity, Box.GetCenter(), Box.GetSize() / CubeSize);
}

void AddBlocks(AActor& Actor, const concrete::Blocks& Blocks, concrete::Finish Finish)
{
	TArray<FTransform> Transforms;
	TArray<float> Shapes;
	for (const concrete::Block& Block : Blocks.solid)
	{
		if (Block.finish != Finish) continue;
		Transforms.Add(Filling(ToUnreal(Block.box)));
		Shapes.Append(ShapeOf(Block));
	}
	if (Transforms.IsEmpty()) return;

	UMaterialInstanceDynamic* Material = MaterialOf(Finish, Blocks, &Actor);
	Material->SetScalarParameterValue(TEXT("bRoom"), Blocks.floor ? 1 : 0);
	Material->SetScalarParameterValue(TEXT("FloorLevel"), Blocks.floor.value_or(0));
	Material->SetScalarParameterValue(TEXT("Damp"), Blocks.casting.damp / 100.f);
	Material->SetScalarParameterValue(TEXT("Outside"), Blocks.sky ? 1 : 0);
	Material->SetScalarParameterValue(
		TEXT("Furniture"), Finish == concrete::Finish::furniture ? 1 : 0);
	if (Blocks.sky && Blocks.sky->rain)
	{
		Material->SetScalarParameterValue(TEXT("Rain"), 1);
		SetBox(*Material, TEXT("Shelter"), ToUnreal(Blocks.sky->rain->shelter));
	}

	if (Finish == concrete::Finish::water && Blocks.ball && Blocks.ball->dripping)
	{
		FLinearColor Drip(ToUnreal(Blocks.ball->centre));
		Drip.B = CourseOf(*Blocks.ball).ReachesWater;
		Material->SetVectorParameterValue(TEXT("Drip"), Drip);
		Material->SetScalarParameterValue(TEXT("Dripping"), 1);
	}

	auto& Component = Attach<UInstancedStaticMeshComponent>(Actor);
	Component.SetStaticMesh(Cube());
	Component.SetMaterial(0, Material);
	Component.SetCollisionProfileName(TEXT("BlockAll"));
	Component.SetCastShadow(Finish != concrete::Finish::water);
	Component.SetNumCustomDataFloats(Shapes.Num() / Transforms.Num());
	Component.AddInstances(Transforms, false);
	for (int32 I = 0; I < Transforms.Num(); ++I)
	{
		const int32 Count = Component.NumCustomDataFloats;
		Component.SetCustomData(I, MakeArrayView(&Shapes[I * Count], Count));
	}
	Component.RegisterComponent();
}

void AddBarrier(AActor& Actor, const FBox& Box)
{
	auto& Component = Attach<UBoxComponent>(Actor);
	Component.SetBoxExtent(Box.GetExtent());
	Component.SetWorldLocation(Box.GetCenter());
	Component.SetCollisionProfileName(TEXT("InvisibleWall"));
	Component.RegisterComponent();
}

// The air that drops fall through, from where they hang to where they land.
void AddDrops(AActor& Actor, const FVector& From, double To, double Delay)
{
	constexpr double Across = 6;
	UMaterialInstanceDynamic* Material =
		MaterialFrom(TEXT("/Game/Concrete/M_Drops.M_Drops"), &Actor);
	Material->SetVectorParameterValue(TEXT("Axis"), FLinearColor(From));
	Material->SetScalarParameterValue(TEXT("Top"), From.Z);
	Material->SetScalarParameterValue(TEXT("Delay"), Delay);

	const FVector Half(Across / 2, Across / 2, 0);
	auto& Component = Attach<UStaticMeshComponent>(Actor);
	Component.SetStaticMesh(Cube());
	Component.SetMaterial(0, Material);
	Component.SetWorldTransform(
		Filling(FBox(FVector(From.X, From.Y, To) - Half, From + Half)));
	Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component.SetCastShadow(false);
	Component.SetVisibleInRayTracing(false);
	Component.bAffectDynamicIndirectLighting = false;
	Component.bAffectDistanceFieldLighting = false;
	Component.RegisterComponent();
}

void AddBall(AActor& Actor, const concrete::Ball& Ball, const concrete::Sky* Sky)
{
	constexpr double MeshRadius = 50;
	const FVector Center = ToUnreal(Ball.centre);
	UMaterialInstanceDynamic* Material =
		MaterialFrom(TEXT("/Game/Concrete/M_Sphere.M_Sphere"), &Actor);
	Material->SetScalarParameterValue(TEXT("Radius"), Ball.radius);
	Material->SetScalarParameterValue(TEXT("Lot"), FMath::Frac(Ball.radius * 0.618));
	if (Sky && Sky->rain)
	{
		Material->SetScalarParameterValue(TEXT("Rain"), 1);
		SetBox(*Material, TEXT("Shelter"), ToUnreal(Sky->rain->shelter));
	}
	if (Ball.dripping)
	{
		const FCourse Course = CourseOf(Ball);
		const FVector Radius(0, 0, Ball.radius);
		const FVector Hole(Center.X, Center.Y, Ball.dripping->from);
		Material->SetScalarParameterValue(TEXT("Dripping"), 1);
		Material->SetScalarParameterValue(TEXT("Landing"), Course.Lands);
		AddDrops(Actor, Hole, Center.Z + Ball.radius, 0);
		AddDrops(Actor, Center - Radius, Ball.dripping->water, Course.LeavesBelow);
	}

	auto& Component = Attach<UStaticMeshComponent>(Actor);
	Component.SetStaticMesh(
		LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Concrete/SM_Sphere.SM_Sphere")));
	Component.SetMaterial(0, Material);
	Component.SetWorldTransform(
		FTransform(FQuat::Identity, Center, FVector(Ball.radius / MeshRadius)));
	Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component.RegisterComponent();

	auto& Solid = Attach<USphereComponent>(Actor);
	Solid.SetSphereRadius(Ball.radius);
	Solid.SetWorldLocation(Center);
	Solid.SetCollisionProfileName(TEXT("BlockAll"));
	Solid.RegisterComponent();
}

// The luminous surface itself. The light it casts comes from a light component.
void AddShine(AActor& Actor, const concrete::Glow& Glow, float Nits)
{
	UMaterialInstanceDynamic* Material = MaterialFrom(
		TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"), &Actor);
	Material->SetVectorParameterValue(
		TEXT("Color"), FLinearColor::MakeFromColorTemperature(Glow.kelvin) * Nits);

	auto& Component = Attach<UStaticMeshComponent>(Actor);
	Component.SetStaticMesh(Cube());
	Component.SetMaterial(0, Material);
	Component.SetWorldTransform(Filling(ToUnreal(Glow.box)));
	Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component.SetCastShadow(false);
	Component.bAffectDynamicIndirectLighting = false;
	Component.RegisterComponent();
}

void Prepare(ULocalLightComponent& Light, const concrete::Glow& Glow)
{
	Light.bUseTemperature = true;
	Light.Temperature = Glow.kelvin;
	Light.AttenuationRadius = LightReach;
}

void AddPanel(AActor& Actor, const concrete::Glow& Glow)
{
	const FBox Box = ToUnreal(Glow.box);
	const FVector Towards = ToUnreal(Glow.towards);
	const FVector Up = Towards.Z != 0 ? FVector::XAxisVector : FVector::ZAxisVector;
	const FVector Across = FVector::CrossProduct(Up, Towards);
	const float Nits = PanelNits * Glow.strength / 100;

	auto& Light = Attach<URectLightComponent>(Actor);
	Prepare(Light, Glow);
	Light.IntensityUnits = ELightUnits::Nits;
	Light.Intensity = Nits;
	Light.SourceWidth = FMath::Abs(Box.GetSize() | Across);
	Light.SourceHeight = FMath::Abs(Box.GetSize() | Up);
	Light.BarnDoorLength = 0;
	Light.SetWorldLocationAndRotation(Box.GetCenter() + Towards * 2,
		FRotationMatrix::MakeFromXZ(Towards, Up).ToQuat());
	Light.RegisterComponent();
	AddShine(Actor, Glow, Nits);
}

void AddLamp(AActor& Actor, const concrete::Glow& Glow)
{
	const FBox Box = ToUnreal(Glow.box);
	auto& Light = Attach<UPointLightComponent>(Actor);
	Prepare(Light, Glow);
	Light.IntensityUnits = ELightUnits::Candelas;
	Light.Intensity = LampCandelas * Glow.strength / 100;
	Light.SourceRadius = Box.GetExtent().X;
	Light.SetWorldLocation(Box.GetCenter());
	Light.RegisterComponent();
	AddShine(Actor, Glow, LampNits * Glow.strength / 100);
}

void AddRain(AActor& Actor, const concrete::Rain& Rain, float Nits)
{
	constexpr double Above = 2000;
	const auto Top = [&](concrete::Heading Side) {
		return float(Rain.walls[static_cast<std::size_t>(Side)]);
	};
	UMaterialInstanceDynamic* Material =
		MaterialFrom(TEXT("/Game/Concrete/M_Rain.M_Rain"), &Actor);
	FBox Room = ToUnreal(Rain.room);
	SetBox(*Material, TEXT("Room"), Room);
	SetBox(*Material, TEXT("Shelter"), ToUnreal(Rain.shelter));
	// North is X here, and east is Y.
	Material->SetVectorParameterValue(TEXT("WallsAhead"),
		FLinearColor(Top(concrete::Heading::north), Top(concrete::Heading::east), 0));
	Material->SetVectorParameterValue(TEXT("WallsBehind"),
		FLinearColor(Top(concrete::Heading::south), Top(concrete::Heading::west), 0));
	Material->SetScalarParameterValue(TEXT("Nits"), Nits);

	Room.Max.Z += Above;
	auto& Component = Attach<UStaticMeshComponent>(Actor);
	Component.SetStaticMesh(Cube());
	Component.SetMaterial(0, Material);
	Component.SetWorldTransform(Filling(Room));
	Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component.SetCastShadow(false);
	Component.SetVisibleInRayTracing(false);
	Component.bAffectDynamicIndirectLighting = false;
	Component.bAffectDistanceFieldLighting = false;
	Component.RegisterComponent();
}

// The sky, what it sheds, and the haze that hides where the sea ends.
void AddSky(AActor& Actor, const concrete::Sky& Sky, const FVector& Center)
{
	constexpr double Radius = 400000, SphereRadius = 50, SunHeight = 0.16;
	const float Strength = Sky.strength / 100.f;
	const float Nits = (Sky.dawn ? DawnNits : Sky.rain ? RainNits : SkyNits) * Strength;
	const FVector Sun = (ToUnreal(Sky.sun) + FVector(0.25, 0.25, SunHeight)).GetSafeNormal();

	UMaterialInstanceDynamic* Material =
		MaterialFrom(TEXT("/Game/Concrete/M_Sky.M_Sky"), &Actor);
	Material->SetVectorParameterValue(TEXT("Sun"), FLinearColor(Sun));
	Material->SetScalarParameterValue(TEXT("Dawn"), Sky.dawn ? 1 : 0);
	Material->SetScalarParameterValue(TEXT("Nits"), Nits);
	auto& Dome = Attach<UStaticMeshComponent>(Actor);
	Dome.SetStaticMesh(
		LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Dome.SetMaterial(0, Material);
	Dome.SetWorldTransform(
		FTransform(FQuat::Identity, Center, FVector(Radius / SphereRadius)));
	Dome.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dome.SetCastShadow(false);
	Dome.bAffectDynamicIndirectLighting = false;
	Dome.bAffectDistanceFieldLighting = false;
	Dome.RegisterComponent();

	auto& Shed = Attach<USkyLightComponent>(Actor);
	Shed.SetMobility(EComponentMobility::Movable);
	Shed.bRealTimeCapture = true;
	Shed.bLowerHemisphereIsBlack = false;
	Shed.RegisterComponent();

	if (Sky.dawn)
	{
		auto& Light = Attach<UDirectionalLightComponent>(Actor);
		Light.SetMobility(EComponentMobility::Movable);
		Light.Intensity = SunLux * Strength;
		Light.bUseTemperature = true;
		Light.Temperature = 4000;
		Light.LightSourceAngle = 1.5f;
		Light.SetWorldRotation((-Sun).Rotation());
		Light.RegisterComponent();
	}

	auto& Fog = Attach<UExponentialHeightFogComponent>(Actor);
	Fog.SetWorldLocation(Center);
	Fog.FogDensity = Sky.rain ? 0.02f : 0.012f;
	Fog.FogHeightFalloff = 0.02f;
	Fog.FogInscatteringLuminance =
		(Sky.dawn ? FLinearColor(0.75f, 0.6f, 0.55f) : FLinearColor(0.58f, 0.61f, 0.66f)) * Nits;
	Fog.RegisterComponent();
	if (Sky.rain) AddRain(Actor, *Sky.rain, Nits);
}
} // namespace

AActor* Raise(UWorld& World, const concrete::Blocks& Blocks)
{
	AActor* Actor = World.SpawnActor<AActor>();
	auto* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();

	for (const auto Finish :
		{concrete::Finish::concrete, concrete::Finish::furniture, concrete::Finish::water,
			concrete::Finish::fallingWater, concrete::Finish::object, concrete::Finish::canvas})
	{
		AddBlocks(*Actor, Blocks, Finish);
	}
	for (const concrete::Box& Barrier : Blocks.barriers) AddBarrier(*Actor, ToUnreal(Barrier));
	if (Blocks.ball) AddBall(*Actor, *Blocks.ball, Blocks.sky ? &*Blocks.sky : nullptr);
	for (const concrete::Glow& Glow : Blocks.glows)
	{
		if (Glow.towards == concrete::Vec{}) AddLamp(*Actor, Glow);
		else AddPanel(*Actor, Glow);
	}
	if (Blocks.sky)
	{
		const FBox Floor = ToUnreal(Blocks.solid.front().box);
		AddSky(*Actor, *Blocks.sky, Floor.GetCenter());
	}
	return Actor;
}
