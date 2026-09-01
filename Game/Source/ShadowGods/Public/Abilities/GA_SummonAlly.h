#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_SummonAlly.generated.h"

/**
 * InvokeDeva talent. Spawns SummonClass near the caster for SummonDurationSeconds, then destroys
 * it. Deliberately generic (no bespoke ally-AI is built this phase - see GDD non-goals): SummonClass
 * is whatever pawn a Blueprint child points it at; behaviour comes from that pawn's own
 * AIController/Behavior Tree once one exists.
 */
UCLASS()
class SHADOWGODS_API UGA_SummonAlly : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Summon")
	TSubclassOf<APawn> SummonClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Summon")
	float SummonDurationSeconds = 20.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Summon")
	float SummonOffsetDistance = 200.f;
};
