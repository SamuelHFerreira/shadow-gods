#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayTagContainer.h"
#include "Core/ShadowGodsDifficulty.h"
#include "ShadowGodsGameState.generated.h"

/**
 * Replicated world state. EclipseTimerSeconds/WorldStateTags are the mechanical hook for the
 * Eric/eclipse main-story beat (see GDD/cosmology.md and GDD/continents/continent-01-valcrest.md) -
 * a simple debug-adjustable countdown, not a full event-scripting system (see GDD non-goals).
 */
UCLASS()
class SHADOWGODS_API AShadowGodsGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|World")
	FGameplayTagContainer WorldStateTags;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|World")
	float EclipseTimerSeconds = 0.f;

	/** Chosen once per session by AShadowGodsGameMode (URL option, command line or start menu). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "ShadowGods|World")
	EShadowGodsDifficulty Difficulty = EShadowGodsDifficulty::Normal;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|World")
	FShadowGodsDifficultySettings GetDifficultySettings() const { return ShadowGodsDifficulty::GetSettings(Difficulty); }

	/** Server-only; no-ops on clients. */
	UFUNCTION(BlueprintCallable, Category = "ShadowGods|World")
	void SetWorldStateTag(FGameplayTag Tag, bool bActive);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};
