#pragma once

#include "CoreMinimal.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "ActiveGameplayEffectHandle.h"
#include "ShadowGodsEnemy_Beastkin.generated.h"

class UGameplayEffect;

struct FOnAttributeChangeData;

/**
 * Elite enemy with a phase transition at ~PhaseTwoHealthPercentThreshold HP into a buffed
 * "Fury Bestial" state, mirroring the source lore's "modo god mallar" beast form - and the
 * in-fiction origin of the player's own quest-gated Talent_War_BeastformShift (UGA_BeastformTransform).
 * Phase two applies PhaseTwoEffectClass and speeds up the moveset; a reset (the player died)
 * returns it to phase one.
 */
UCLASS()
class SHADOWGODS_API AShadowGodsEnemy_Beastkin : public AShadowGodsEnemyCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsEnemy_Beastkin();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void ResetEncounterState() override;

	UFUNCTION(BlueprintPure, Category = "ShadowGods|Beastkin")
	bool IsInPhaseTwo() const { return bPhaseTwoTriggered; }
	virtual bool IsEnraged() const override { return bPhaseTwoTriggered; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Beastkin")
	TSubclassOf<UGameplayEffect> PhaseTwoEffectClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Beastkin")
	float PhaseTwoHealthPercentThreshold = 0.5f;

private:
	void HandleHealthChanged(const FOnAttributeChangeData& Data);
	void SetPhaseTwo(bool bEnable);

	UFUNCTION()
	void OnRep_PhaseTwo();

	UPROPERTY(ReplicatedUsing = OnRep_PhaseTwo)
	bool bPhaseTwoTriggered = false;

	FActiveGameplayEffectHandle PhaseTwoEffectHandle;
	float PhaseOneWindupScale = 1.f;
	float PhaseOneRecoveryScale = 1.f;
};
