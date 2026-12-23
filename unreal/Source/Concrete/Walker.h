#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "Walker.generated.h"

class ADream;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

// The dreamer: 1.8 m tall, at a walking pace. Hold shift to hurry.
//
// For checking the walk unattended:
//   -Autopilot=<rooms>  walk the way previews do, then quit
//   -Climb              on the way, climb everything there is to climb
//   -Shots=<rooms>      save pictures of these rooms, such as 1,6,13, then quit
//   -Settle=<seconds>   how long the light settles before each picture
UCLASS()
class AWalker : public ACharacter
{
	GENERATED_BODY()

public:
	static constexpr float HalfHeight = 90;

	AWalker();
	virtual void PawnClientRestart() override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY()
	TObjectPtr<ADream> Dream;

private:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void Hurry();
	void Stroll();
	void WakeUp();
	void SmoothSteps(float DeltaSeconds);
	void DimStairs(float DeltaSeconds);
	void Wander(float DeltaSeconds);
	void TakeShots(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;
	UPROPERTY()
	TObjectPtr<UInputMappingContext> Keys;
	UPROPERTY()
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;
	UPROPERTY()
	TObjectPtr<UInputAction> HurryAction;
	UPROPERTY()
	TObjectPtr<UInputAction> WakeAction;

	double EyeLevel = 0; // in the world, trailing behind the steps

	float Dusk = 0; // from 0 in a room to 1 inside a stair

	bool bClimbing = false;
	int32 RoomsToWander = 0;
	int32 RoomsSeen = 0;
	int32 CurrentRoom = 0;
	TArray<FString> RoomsToShoot;
	int32 View = -1;
	float Pause = 0;
	float SettleSeconds = 10; // eyes adapt slowly
	float Stuck = 0;
	TArray<FVector> Waypoints;
};
