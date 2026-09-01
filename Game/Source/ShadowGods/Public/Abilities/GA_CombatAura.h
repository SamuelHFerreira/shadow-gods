#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_CombatAura.generated.h"

/**
 * Generic self-buff-for-a-duration ability. AuraEffectClass is expected to be a periodic/duration
 * GameplayEffect (e.g. a damage buff for Aura of Fire, a Health-regen periodic for Aura of Water -
 * see GDD/classes-and-talents.md). Reused via Blueprint children BP_GA_AuraOfFire / BP_GA_AuraOfWater.
 */
UCLASS()
class SHADOWGODS_API UGA_CombatAura : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Aura")
	TSubclassOf<UGameplayEffect> AuraEffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Aura")
	float DurationSeconds = 6.f;
};
