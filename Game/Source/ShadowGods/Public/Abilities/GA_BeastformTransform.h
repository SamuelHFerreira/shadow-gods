#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_BeastformTransform.generated.h"

/**
 * Talent_War_BeastformShift - the reference example of a quest-gated talent (UC_BeastHunt_Complete,
 * see GDD/classes-and-talents.md), mirroring the source lore's "modo god mallar" beast form.
 * Scales the avatar up and applies BeastformEffectClass (expected: a temporary stat buff, and per
 * the source lore's spirit of the mechanic, a per-tick HP drain modelled on BeastformEffectClass's
 * own periodic component - not hardcoded here) for BeastformDurationSeconds, then reverts both.
 */
UCLASS()
class SHADOWGODS_API UGA_BeastformTransform : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Beastform")
	TSubclassOf<UGameplayEffect> BeastformEffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Beastform")
	float BeastformDurationSeconds = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Beastform")
	float BeastformScaleMultiplier = 1.3f;

private:
	/** UFUNCTION so it can be bound to UAbilityTask_WaitDelay::OnFinish (a dynamic delegate). */
	UFUNCTION()
	void EndBeastform();

	void RevertBeastform();

	FVector OriginalScale = FVector::OneVector;
	bool bTransformed = false;
	FActiveGameplayEffectHandle ActiveBeastformEffectHandle;
};
