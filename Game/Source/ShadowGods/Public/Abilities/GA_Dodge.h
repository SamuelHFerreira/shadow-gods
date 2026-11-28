#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_Dodge.generated.h"

/**
 * Universal dodge roll, granted to every character at spawn (see AShadowGodsCharacterBase).
 * Moves the character DodgeDistance along its movement input (backwards if there is none) with a
 * root-motion force, and grants State.Invulnerable (checked by UExecCalc_Damage) for the first
 * IFrameSeconds. IFrameEffectClass is optional: a GameplayEffect for extra on-dodge effects.
 */
UCLASS()
class SHADOWGODS_API UGA_Dodge : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_Dodge();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Dodge")
	TSubclassOf<UGameplayEffect> IFrameEffectClass;

	/** Total roll length. Stands in for a dodge-roll montage until animation exists. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Dodge")
	float DodgeDurationSeconds = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Dodge")
	float IFrameSeconds = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Dodge")
	float DodgeDistance = 350.f;

private:
	UFUNCTION()
	void OnIFramesFinished();

	void SetInvulnerable(bool bInvulnerable);

	bool bInvulnerableApplied = false;
};
