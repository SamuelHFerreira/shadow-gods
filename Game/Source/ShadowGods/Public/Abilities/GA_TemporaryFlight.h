#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_TemporaryFlight.generated.h"

/** Temporary flight (Wings talent). Directly toggles CharacterMovementComponent's movement mode - flight isn't an attribute/tag effect, so this can't be expressed as a plain GameplayEffect. */
UCLASS()
class SHADOWGODS_API UGA_TemporaryFlight : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Flight")
	float FlightDurationSeconds = 8.f;

private:
	/** UFUNCTION so it can be bound to UAbilityTask_WaitDelay::OnFinish (a dynamic delegate). */
	UFUNCTION()
	void EndFlight();
};
