#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ExecCalc_Damage.generated.h"

/** What a blocked frontal hit costs, per guard tier. */
struct FShadowGodsGuardValues
{
	/** Fraction of the hit's health damage that still gets through. */
	float DamageFraction = 1.f;
	/** Fraction of the poise damage that still gets through. */
	float PoiseFraction = 1.f;
	/** Stamina spent per point of the hit's (unblocked) damage. */
	float StaminaPerDamage = 1.f;
};

/**
 * Computes HP damage (AttackPower + SetByCaller base vs. target Defense) and poise damage
 * (SetByCaller base only) in one pass, honouring the State.Invulnerable tag (dodge i-frames)
 * by zeroing both outputs. Abilities set "Data.Damage.Base" / "Data.Damage.PoiseBase" via
 * SetByCaller magnitudes on the GameplayEffectSpec before applying it - see UGA_MeleeStrike /
 * UGA_RangedBolt.
 *
 * Blocking (State.Blocking) is resolved here too: frontal hits are reduced by the target's guard
 * tier (GetGuardValues), a perfect block (AShadowGodsCharacterBase::IsInPerfectBlockWindow) stops
 * the hit, and too little stamina breaks the guard. The outcome is reported to clients through
 * AShadowGodsCharacterBase::ReportHitFeedback.
 */
UCLASS()
class SHADOWGODS_API UExecCalc_Damage : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UExecCalc_Damage();

	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams, FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;

	static FShadowGodsGuardValues GetGuardValues(EShadowGodsGuardTier Tier);

	/** A perfect block still costs this fraction of the normal block's stamina. */
	static constexpr float PerfectBlockStaminaFraction = 0.25f;
};
