#include "Abilities/ExecCalc_Damage.h"
#include "AbilitySystemComponent.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "ShadowGodsGameplayTags.h"

struct FShadowGodsDamageCaptures
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(AttackPower);
	DECLARE_ATTRIBUTE_CAPTUREDEF(Defense);

	FShadowGodsDamageCaptures()
	{
		DEFINE_ATTRIBUTE_CAPTUREDEF(UShadowGodsCoreAttributeSet, AttackPower, Source, false);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UShadowGodsCoreAttributeSet, Defense, Target, false);
	}
};

static const FShadowGodsDamageCaptures& GetShadowGodsDamageCaptures()
{
	static FShadowGodsDamageCaptures Captures;
	return Captures;
}

UExecCalc_Damage::UExecCalc_Damage()
{
	RelevantAttributesToCapture.Add(GetShadowGodsDamageCaptures().AttackPowerDef);
	RelevantAttributesToCapture.Add(GetShadowGodsDamageCaptures().DefenseDef);
}

void UExecCalc_Damage::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams, FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();

	if (TargetASC && TargetASC->HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Invulnerable))
	{
		// Dodge i-frames (or any other source of this tag) fully negate both damage types.
		return;
	}

	FAggregatorEvaluateParameters EvaluationParameters;
	EvaluationParameters.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	EvaluationParameters.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	float AttackPower = 0.f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetShadowGodsDamageCaptures().AttackPowerDef, EvaluationParameters, AttackPower);

	float Defense = 0.f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(GetShadowGodsDamageCaptures().DefenseDef, EvaluationParameters, Defense);

	const float BaseDamage = Spec.GetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(FName("Data.Damage.Base")), false, 0.f);
	const float BasePoiseDamage = Spec.GetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(FName("Data.Damage.PoiseBase")), false, 0.f);

	const float MitigatedDamage = FMath::Max(0.f, (BaseDamage + AttackPower) - Defense);
	if (MitigatedDamage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UShadowGodsCoreAttributeSet::GetIncomingDamageAttribute(), EGameplayModOp::Additive, MitigatedDamage));
	}

	if (BasePoiseDamage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UShadowGodsCoreAttributeSet::GetIncomingPoiseDamageAttribute(), EGameplayModOp::Additive, BasePoiseDamage));
	}
}
