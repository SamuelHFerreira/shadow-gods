#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_ThrownFlask.generated.h"

/**
 * Generic thrown area attack: an alchemical flask lobbed at the target (or ahead, out to Range),
 * which bursts after FuseSeconds, hurting every hostile within BlastRadius of where it landed. The
 * landing spot is fixed when it's thrown, so a foe who sees it coming can step out of the blast.
 * Used by the Sailor's Powder Flask.
 */
UCLASS()
class SHADOWGODS_API UGA_ThrownFlask : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_ThrownFlask();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Flask")
	float DamageBase = 24.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Flask")
	float PoiseDamageBase = 30.f;

	/** How far it can be thrown. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Flask")
	float Range = 900.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Flask")
	float BlastRadius = 300.f;

	/** The throw itself (the thrower can't act meanwhile). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Flask")
	float ThrowSeconds = 0.35f;

	/** From the throw to the burst. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Flask")
	float FuseSeconds = 0.6f;

private:
	UFUNCTION()
	void OnThrown();

	UFUNCTION()
	void OnBurst();

	FVector LandingSpot = FVector::ZeroVector;
};
