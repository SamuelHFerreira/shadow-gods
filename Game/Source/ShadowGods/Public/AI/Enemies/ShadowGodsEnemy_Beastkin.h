#pragma once

#include "CoreMinimal.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "ShadowGodsEnemy_Beastkin.generated.h"

class UGameplayEffect;

struct FOnAttributeChangeData;

/**
 * Elite enemy with a phase transition at ~PhaseTwoHealthPercentThreshold HP into a buffed
 * "Fury Bestial" state, mirroring the source lore's "modo god mallar" beast form - and the
 * in-fiction origin of the player's own quest-gated Talent_War_BeastformShift (UGA_BeastformTransform).
 * The Behavior Tree's own HP% decorator switches AI sub-behaviour; this class only applies the
 * mechanical buff exactly once.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_Beastkin : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsEnemy_Beastkin();

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Beastkin")
	TSubclassOf<UGameplayEffect> PhaseTwoEffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Beastkin")
	float PhaseTwoHealthPercentThreshold = 0.5f;

private:
	void HandleHealthChanged(const FOnAttributeChangeData& Data);

	bool bPhaseTwoTriggered = false;
};
