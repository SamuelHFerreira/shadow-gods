#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "ExecCalc_Damage.generated.h"

/**
 * Computes HP damage (AttackPower + SetByCaller base vs. target Defense) and poise damage
 * (SetByCaller base only) in one pass, honouring the State.Invulnerable tag (dodge i-frames)
 * by zeroing both outputs. Abilities set "Data.Damage.Base" / "Data.Damage.PoiseBase" via
 * SetByCaller magnitudes on the GameplayEffectSpec before applying it - see UGA_MeleeStrike /
 * UGA_RangedBolt.
 */
UCLASS()
class SHADOWGODS_API UExecCalc_Damage : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UExecCalc_Damage();

	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams, FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
