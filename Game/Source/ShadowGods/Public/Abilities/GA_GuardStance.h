#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_GuardStance.generated.h"

/**
 * Held guard stance on the Block input. Every player has one: the Warrior's Shield Block talent,
 * or this base class, granted at character creation to everyone else. Stays active - owning
 * State.Blocking, which UExecCalc_Damage turns into stamina-for-health damage reduction against
 * frontal hits, scaled by the character's guard tier (shield, buckler or weapon) - until the bound
 * input releases. Raising it tells the character, which opens the perfect-block window.
 * GuardEffectClass (optional) is a defense-boost GE applied for the duration and always cleaned up
 * in EndAbility, regardless of how the ability ends.
 */
UCLASS()
class SHADOWGODS_API UGA_GuardStance : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_GuardStance();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Guard")
	TSubclassOf<UGameplayEffect> GuardEffectClass;

private:
	FActiveGameplayEffectHandle ActiveGuardEffectHandle;
};
