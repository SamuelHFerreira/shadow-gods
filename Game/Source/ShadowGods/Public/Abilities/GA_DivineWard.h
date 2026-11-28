#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_DivineWard.generated.h"

/**
 * DivineIntervention talent. Simplified to a short self-only invulnerability ward (reusing the
 * same State.Invulnerable mechanism as UGA_Dodge's i-frames) rather than true area damage-shield
 * absorption math, which would need a dedicated ExecCalc to consume a shield pool before HP -
 * out of scope for this phase. WardEffectClass is expected to grant State.Invulnerable.
 */
UCLASS()
class SHADOWGODS_API UGA_DivineWard : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_DivineWard();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ward")
	TSubclassOf<UGameplayEffect> WardEffectClass;

	/** How long State.Invulnerable is held (the ability owns the tag while active). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Ward")
	float WardDurationSeconds = 3.f;
};
