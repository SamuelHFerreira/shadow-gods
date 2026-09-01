#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "GA_ShadowGodsBase.generated.h"

/**
 * Common base for every ShadowGods gameplay ability. InputID declares which local input slot
 * (see EShadowGodsAbilityInputID) this ability expects to be bound to when granted - read by
 * UShadowGodsProgressionSubsystem, not enforced here. ApplyDamageToTarget is the one shared
 * helper concrete attack abilities (UGA_MeleeStrike, UGA_RangedBolt) use to run damage through
 * UExecCalc_Damage via DamageEffectClass, so damage math lives in exactly one place.
 */
UCLASS(Abstract)
class SHADOWGODS_API UGA_ShadowGodsBase : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_ShadowGodsBase();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Input")
	EShadowGodsAbilityInputID InputID = EShadowGodsAbilityInputID::None;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Combat")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	UFUNCTION(BlueprintCallable, Category = "ShadowGods|Combat")
	void ApplyDamageToTarget(AActor* TargetActor, float BaseDamage, float BasePoiseDamage) const;
};
