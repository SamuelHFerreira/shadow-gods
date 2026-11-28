#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_RangedBolt.generated.h"

/**
 * Generic ranged attack: a telegraphed cast (CastSeconds) followed by an instant sphere sweep
 * along the aim direction (no projectile actor/VFX exist yet - see GDD non-goals). The aim
 * direction is locked when the cast starts unless bReaimOnRelease is set, so a defender who
 * watches the telegraph can sidestep it. Reused by Arcane Bolt (Sorcerer) and the Cultist
 * Warlock's Forbidden Bolt.
 */
UCLASS()
class SHADOWGODS_API UGA_RangedBolt : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_RangedBolt();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float DamageBase = 15.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float PoiseDamageBase = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float Range = 2500.f;

	/** Radius of the bolt's sweep - generous so aiming doesn't need pixel precision. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float BoltRadius = 35.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float CastSeconds = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float RecoverySeconds = 0.4f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	bool bReaimOnRelease = true;

private:
	UFUNCTION()
	void OnCastFinished();

	UFUNCTION()
	void OnRecoveryFinished();

	FVector LockedAimDirection = FVector::ForwardVector;
	TWeakObjectPtr<AActor> CurrentTarget;
};
