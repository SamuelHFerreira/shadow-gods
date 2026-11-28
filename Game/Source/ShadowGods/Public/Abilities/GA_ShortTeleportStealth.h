#pragma once

#include "CoreMinimal.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "GA_ShortTeleportStealth.generated.h"

/** Short forward teleport + a brief stealth GameplayEffect. Used by BP_GA_ShadowStep (Rogue). */
UCLASS()
class SHADOWGODS_API UGA_ShortTeleportStealth : public UGA_ShadowGodsBase
{
	GENERATED_BODY()

public:
	UGA_ShortTeleportStealth();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Stealth")
	float TeleportDistance = 400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Stealth")
	TSubclassOf<UGameplayEffect> StealthEffectClass;

	/** How long State.Stealth (AI ignores the character) and State.Invulnerable are held. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Stealth")
	float StealthSeconds = 1.5f;
};
