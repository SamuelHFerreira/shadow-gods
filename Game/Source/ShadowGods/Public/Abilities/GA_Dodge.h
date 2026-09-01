#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_Dodge.generated.h"

/**
 * Universal dodge, granted to every character at spawn (see AShadowGodsCharacterBase). Applies
 * IFrameEffectClass (expected to grant State.Invulnerable, checked by UExecCalc_Damage) for
 * DodgeDurationSeconds, then ends. No animation/root-motion this phase (see GDD non-goals) -
 * DodgeDurationSeconds stands in for a real dodge-roll montage length.
 */
UCLASS()
class SHADOWGODS_API UGA_Dodge : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_Dodge();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Dodge")
	TSubclassOf<UGameplayEffect> IFrameEffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Dodge")
	float DodgeDurationSeconds = 0.5f;
};
