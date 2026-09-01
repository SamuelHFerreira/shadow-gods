#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_RangedBolt.generated.h"

/**
 * Generic ranged-attack ability implemented as an instant hitscan line trace (no projectile
 * actor/VFX exist yet - see GDD non-goals). Reused by BP_GA_ArcaneBolt (Sorcerer) and the enemy
 * Cultist Warlock's BP_GA_Enemy_ForbiddenBolt. A real travelling-projectile version is a natural
 * follow-up once art/VFX exist.
 */
UCLASS()
class SHADOWGODS_API UGA_RangedBolt : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float DamageBase = 15.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ranged")
	float Range = 2500.f;
};
