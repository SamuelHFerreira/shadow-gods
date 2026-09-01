#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_MeleeStrike.generated.h"

/**
 * Generic melee-strike ability: a sphere overlap in front of the avatar, damage/poise-damage run
 * through UGA_ShadowGodsBase::ApplyDamageToTarget (-> UExecCalc_Damage). Tune per-talent via
 * Blueprint children: BP_GA_HeavySlash, BP_GA_ShieldBash (high PoiseDamageBase, low DamageBase -
 * stands in for a guaranteed-stagger charge attack without needing bespoke charge/gap-closer
 * code), BP_GA_SmiteEcho, and the enemy Cultist's ranged variant is UGA_RangedBolt instead.
 */
UCLASS()
class SHADOWGODS_API UGA_MeleeStrike : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_MeleeStrike();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float DamageBase = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float PoiseDamageBase = 10.f;

	/** How far in front of the avatar the strike's hit-check is centred. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float Range = 150.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	float Radius = 120.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Melee")
	int32 MaxTargets = 1;
};
