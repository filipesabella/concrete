#include "Walker.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Dream.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogWalker, Log, All);

namespace
{
constexpr float EyesAboveFloor = 168;
constexpr float StrollSpeed = 150, HurrySpeed = 400;
// The engine has already scaled the mouse by its own sensitivity, 0.07.
constexpr float DegreesPerUnit = 1;

UInputAction* MakeAction(UObject* Outer, EInputActionValueType Type)
{
	auto* Action = NewObject<UInputAction>(Outer);
	Action->ValueType = Type;
	return Action;
}

constexpr float RoomExposure = -0.85f;

// Eyes used to the dark: they adapt a little, never enough to make a dark room bright. The
// white point sits between lamplight and dawn, so that one reads warm and the other cold.
void SetEyes(FPostProcessSettings& Settings)
{
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Histogram;
	Settings.bOverride_AutoExposureMinBrightness = true;
	Settings.AutoExposureMinBrightness = 0;
	Settings.bOverride_AutoExposureMaxBrightness = true;
	Settings.AutoExposureMaxBrightness = 6;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = RoomExposure;
	// Heed the bright parts of a view, so that windows do not wash out the floor.
	Settings.bOverride_AutoExposureHighPercent = true;
	Settings.AutoExposureHighPercent = 93;
	Settings.bOverride_LocalExposureHighlightContrastScale = true;
	Settings.LocalExposureHighlightContrastScale = 0.75f;
	Settings.bOverride_WhiteTemp = true;
	Settings.WhiteTemp = 5800;
	Settings.bOverride_LocalExposureShadowContrastScale = true;
	Settings.LocalExposureShadowContrastScale = 0.7f;
}
} // namespace

AWalker::AWalker()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(28, HalfHeight);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation({0, 0, EyesAboveFloor - HalfHeight});
	Camera->bUsePawnControlRotation = true;
	SetEyes(Camera->PostProcessSettings);

	UCharacterMovementComponent& Movement = *GetCharacterMovement();
	Movement.MaxWalkSpeed = StrollSpeed;
	Movement.MaxAcceleration = 600;
	Movement.BrakingDecelerationWalking = 600;
	Movement.MaxStepHeight = 30;
}

void AWalker::BeginPlay()
{
	Super::BeginPlay();
	EyeLevel = GetActorLocation().Z;
	FParse::Value(FCommandLine::Get(), TEXT("-Autopilot="), RoomsToWander);
	bClimbing = FParse::Param(FCommandLine::Get(), TEXT("Climb"));
	FString Rooms;
	FParse::Value(FCommandLine::Get(), TEXT("-Shots="), Rooms, false);
	FParse::Value(FCommandLine::Get(), TEXT("-Settle="), SettleSeconds);
	Rooms.ParseIntoArray(RoomsToShoot, TEXT(","));
	if (RoomsToWander > 0) GetCharacterMovement()->MaxWalkSpeed = HurrySpeed;
}

void AWalker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SmoothSteps(DeltaSeconds);
	DimStairs(DeltaSeconds);
	if (RoomsToWander > 0) Wander(DeltaSeconds);
	if (!RoomsToShoot.IsEmpty()) TakeShots(DeltaSeconds);
}

// Feet climb in 15 cm jumps; eyes should glide.
void AWalker::SmoothSteps(float DeltaSeconds)
{
	constexpr float Speed = 10, Furthest = 30;
	const double Level = GetActorLocation().Z;
	EyeLevel = FMath::Clamp(
		FMath::FInterpTo(EyeLevel, Level, DeltaSeconds, Speed), Level - Furthest, Level + Furthest);
	Camera->SetRelativeLocation({0, 0, EyesAboveFloor - HalfHeight + EyeLevel - Level});
}

// Stairs are twilight. Dim lamps alone cannot make them so, because eyes get used to the dark.
// So in there they open less, bit by bit from the door on.
void AWalker::DimStairs(float DeltaSeconds)
{
	constexpr float Stops = 1, WhollyInside = 250, Speed = 2;
	const float Inside =
		FMath::SmoothStep(0.f, WhollyInside, float(Dream->StairDepth(GetActorLocation())));
	Dusk = FMath::FInterpTo(Dusk, Inside, DeltaSeconds, Speed);
	Camera->PostProcessSettings.AutoExposureBias = RoomExposure - Stops * Dusk;
}

// ---- Input ------------------------------------------------------------------------------

void AWalker::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	MoveAction = MakeAction(this, EInputActionValueType::Axis2D);
	LookAction = MakeAction(this, EInputActionValueType::Axis2D);
	HurryAction = MakeAction(this, EInputActionValueType::Boolean);
	WakeAction = MakeAction(this, EInputActionValueType::Boolean);

	// X is forward and Y is right. A key gives X, so sideways keys swap the axes.
	Keys = NewObject<UInputMappingContext>(this);
	const auto Map = [&](FKey Key, bool bSideways, bool bNegative) {
		FEnhancedActionKeyMapping& Mapping = Keys->MapKey(MoveAction, Key);
		if (bNegative) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Keys));
		if (bSideways) Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Keys));
	};
	for (const FKey& Key : {EKeys::W, EKeys::Up}) Map(Key, false, false);
	for (const FKey& Key : {EKeys::S, EKeys::Down}) Map(Key, false, true);
	for (const FKey& Key : {EKeys::D, EKeys::Right}) Map(Key, true, false);
	for (const FKey& Key : {EKeys::A, EKeys::Left}) Map(Key, true, true);
	Keys->MapKey(LookAction, EKeys::Mouse2D);
	Keys->MapKey(HurryAction, EKeys::LeftShift);
	Keys->MapKey(WakeAction, EKeys::Escape);

	auto* Enhanced = CastChecked<UEnhancedInputComponent>(Input);
	Enhanced->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AWalker::Move);
	Enhanced->BindAction(LookAction, ETriggerEvent::Triggered, this, &AWalker::Look);
	Enhanced->BindAction(HurryAction, ETriggerEvent::Started, this, &AWalker::Hurry);
	Enhanced->BindAction(HurryAction, ETriggerEvent::Completed, this, &AWalker::Stroll);
	Enhanced->BindAction(WakeAction, ETriggerEvent::Started, this, &AWalker::WakeUp);
}

void AWalker::PawnClientRestart()
{
	Super::PawnClientRestart();
	const auto* Player = Cast<APlayerController>(GetController());
	if (!Player || !Keys) return;
	auto* Input =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer());
	if (Input) Input->AddMappingContext(Keys, 0);
}

void AWalker::Move(const FInputActionValue& Value)
{
	const FVector2D Way = Value.Get<FVector2D>();
	const FRotationMatrix Facing(FRotator(0, GetControlRotation().Yaw, 0));
	AddMovementInput(Facing.GetUnitAxis(EAxis::X), Way.X);
	AddMovementInput(Facing.GetUnitAxis(EAxis::Y), Way.Y);
}

void AWalker::Look(const FInputActionValue& Value)
{
	const FVector2D Turn = Value.Get<FVector2D>();
	FRotator Rotation = GetControlRotation();
	Rotation.Yaw += Turn.X * DegreesPerUnit;
	Rotation.Pitch = FMath::ClampAngle(Rotation.Pitch + Turn.Y * DegreesPerUnit, -88, 88);
	GetController()->SetControlRotation(Rotation);
}

void AWalker::Hurry() { GetCharacterMovement()->MaxWalkSpeed = HurrySpeed; }
void AWalker::Stroll() { GetCharacterMovement()->MaxWalkSpeed = StrollSpeed; }

void AWalker::WakeUp()
{
	UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
}

// ---- Autopilot --------------------------------------------------------------------------

void AWalker::Wander(float DeltaSeconds)
{
	constexpr float CloseEnough = 12, GiveUpSeconds = 5;
	if (Dream->Room() != CurrentRoom)
	{
		if (CurrentRoom != 0 && ++RoomsSeen >= RoomsToWander)
		{
			UE_LOG(LogWalker, Display, TEXT("Autopilot finished after %d rooms"), RoomsSeen);
			RoomsToWander = 0;
			WakeUp();
			return;
		}
		CurrentRoom = Dream->Room();
		Waypoints = Dream->Route(bClimbing);
	}
	if (Waypoints.IsEmpty()) return;

	const FVector Entrance = Dream->Entrance().GetLocation();
	const FVector Way = (Waypoints[0] - GetActorLocation()) * FVector(1, 1, 0);
	Stuck = GetVelocity().Size2D() < 10 ? Stuck + DeltaSeconds : 0;
	if (Stuck > GiveUpSeconds)
	{
		UE_LOG(LogWalker, Error, TEXT("Autopilot is stuck in room %d at %s, going to %s"),
			CurrentRoom, *GetActorLocation().ToString(), *Waypoints[0].ToString());
		RoomsToWander = 0;
		WakeUp();
		return;
	}
	if (Way.Size() < CloseEnough)
	{
		constexpr double StepOrTwo = 40;
		const double Feet = GetActorLocation().Z - HalfHeight;
		if (FMath::Abs(Feet - Waypoints[0].Z) > StepOrTwo)
		{
			UE_LOG(LogWalker, Error, TEXT("Autopilot is at the wrong height in room %d: %.0f, not %.0f"),
				CurrentRoom, Feet, Waypoints[0].Z);
		}
		if (Waypoints[0].Equals(Entrance, 1))
		{
			GetController()->SetControlRotation(Dream->Entrance().Rotator());
		}
		Waypoints.RemoveAt(0);
		return;
	}
	AddMovementInput(Way.GetSafeNormal());
	FRotator Rotation = FMath::RInterpTo(GetControlRotation(), Way.Rotation(), DeltaSeconds, 4);
	Rotation.Roll = 0;
	GetController()->SetControlRotation(Rotation);
}

// Views of every room: from the door, close along the wall beside it, from the middle of the
// way through, looking back across, into the stair that leads on, from its first landing, and
// of what stands in the room, if anything does.
void AWalker::TakeShots(float DeltaSeconds)
{
	if (Pause > 0)
	{
		Pause -= DeltaSeconds;
		if (Pause > 0) return;
		FScreenshotRequest::RequestScreenshot(
			FPaths::ProjectSavedDir() / FString::Printf(TEXT("Shots/room-%02d-%d.png"),
				FCString::Atoi(*RoomsToShoot[0]), View + 1),
			false, false);
		return;
	}
	const int32 Views = View >= 0 && Dream->Viewpoint() ? 6 : 5;
	if (++View == Views)
	{
		View = 0;
		RoomsToShoot.RemoveAt(0);
		if (RoomsToShoot.IsEmpty())
		{
			WakeUp();
			return;
		}
	}
	if (View == 0) Dream->JumpTo(FCString::Atoi(*RoomsToShoot[0]));

	const FTransform Entrance = Dream->Entrance();
	const TArray<FVector> Way = Dream->Route();
	const FVector Door = Way[Way.Num() - 3], Landing = Way[Way.Num() - 2];
	const FRotator Ahead = Entrance.Rotator();
	const FTransform Stands[] = {
		FTransform(Ahead + FRotator(3, 0, 0), Entrance.GetLocation()),
		FTransform(Ahead + FRotator(8, 68, 0), Entrance.GetLocation()),
		FTransform(Ahead + FRotator(3, 140, 0), Way[Way.Num() / 2]),
		FTransform((Landing - Door).Rotation(), Door),
		FTransform((Way.Last() - Landing).Rotation(), Landing),
		Dream->Viewpoint().value_or(Entrance)};
	SetActorLocation(Stands[View].GetLocation() + FVector(0, 0, HalfHeight + 2), false, nullptr,
		ETeleportType::TeleportPhysics);
	EyeLevel = GetActorLocation().Z;
	GetController()->SetControlRotation(Stands[View].Rotator());
	Pause = SettleSeconds;
}
