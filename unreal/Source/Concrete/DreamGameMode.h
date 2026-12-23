#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "DreamGameMode.generated.h"

class ADream;

// Reads -Dream=<seed> and -Room=<number> from the command line.
UCLASS()
class ADreamGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADreamGameMode();
	virtual APawn* SpawnDefaultPawnFor_Implementation(
		AController* NewPlayer, AActor* StartSpot) override;
	virtual void FinishRestartPlayer(
		AController* NewPlayer, const FRotator& StartRotation) override;

private:
	ADream& Dream();

	UPROPERTY()
	TObjectPtr<ADream> Current;
};
