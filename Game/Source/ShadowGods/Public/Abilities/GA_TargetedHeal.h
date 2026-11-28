#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_TargetedHeal.generated.h"

/**
 * Self-heal (LayOnHands talent). Heals the caster only this phase - a real ally-targeting flow
 * needs a target-selection/lock-on UI that doesn't exist yet (see GDD non-goals); still useful
 * for Cleric survivability on its own. HealEffectClass is expected to add HealAmount to Health
 * via a "Data.Heal.Base" SetByCaller modifier.
 */
UCLASS()
class SHADOWGODS_API UGA_TargetedHeal : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_TargetedHeal();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Heal")
	TSubclassOf<UGameplayEffect> HealEffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Heal")
	float HealAmount = 30.f;

	/** Channel time before the heal lands; being staggered during it cancels the heal. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Heal")
	float CastSeconds = 0.6f;

private:
	UFUNCTION()
	void OnCastFinished();
};
