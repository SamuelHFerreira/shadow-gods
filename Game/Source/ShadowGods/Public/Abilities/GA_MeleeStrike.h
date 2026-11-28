#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_MeleeStrike.generated.h"

/**
 * Generic melee strike with a telegraphed wind-up: the attacker turns to its target, holds
 * State.Attacking.Windup for WindupSeconds (the window in which the defender can dodge, block or
 * step out of reach), then a sphere overlap in front of it damages hostile characters through
 * UGA_ShadowGodsBase::ApplyDamageToTarget (-> UExecCalc_Damage), then a RecoverySeconds punish
 * window follows. Wind-up/recovery are scaled by the avatar's difficulty scales.
 *
 * Tuned per talent/enemy by native subclasses (see ShadowGodsNativeAbilities.h) or Blueprint children.
 */
UCLASS()
class SHADOWGODS_API UGA_MeleeStrike : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_MeleeStrike();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** Distance from the attacker at which this strike connects (for AI spacing and telegraphs). */
	float GetReach() const { return Range + Radius * 0.5f; }

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float DamageBase = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float PoiseDamageBase = 10.f;

	/** How far in front of the avatar the strike's hit-check is centred. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float Range = 110.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float Radius = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	int32 MaxTargets = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float WindupSeconds = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float RecoverySeconds = 0.35f;

	/** Soft lock-on: the strike turns towards a hostile within this distance before winding up. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float AutoTargetDistance = 450.f;

	/** Forward lunge applied when the strike is released (0 = none). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float LungeDistance = 0.f;

	/** Re-aim at the target when the hit is released (true for players; false makes enemy strikes dodgeable by sidestepping). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	bool bTrackTargetDuringWindup = true;

	void PerformHit();

private:
	UFUNCTION()
	void OnWindupFinished();

	UFUNCTION()
	void OnRecoveryFinished();

	TWeakObjectPtr<AActor> CurrentTarget;
};
