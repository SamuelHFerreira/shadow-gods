#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_Sprint.generated.h"

/**
 * Sprint while the input is held (the Dodge key held down: a tap rolls, a hold sprints - see
 * AShadowGodsPlayerCharacter). Owns State.Sprinting, which AShadowGodsCharacterBase turns into
 * SprintSpeedMultiplier and a stamina drain while moving; an empty stamina bar cancels it. Every
 * other ability cancels a sprint when it activates (Ability.Sprint, see UGA_ShadowGodsBase), so
 * attacking, blocking, rolling or drinking ends it. Granted to every player at character creation.
 */
UCLASS()
class SHADOWGODS_API UGA_Sprint : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_Sprint();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;

	/** Stamina needed to start a sprint (an exhausted character can't sprint straight away). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Sprint")
	float MinStaminaToStart = 15.f;
};
