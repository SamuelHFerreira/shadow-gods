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

	const float BaseDamage = Spec.GetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Base, false, 0.f);
	const float BasePoiseDamage = Spec.GetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_PoiseBase, false, 0.f);
	const float DamageMultiplier = Spec.GetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Multiplier, false, 1.f);

	// Defense subtracts flat damage, but a hit always deals at least MinimumDamageFraction of its
	// raw value - otherwise a high-defense target becomes literally unkillable.
	constexpr float MinimumDamageFraction = 0.2f;
	const float RawDamage = FMath::Max(0.f, BaseDamage + AttackPower);
	float FinalDamage = FMath::Max(RawDamage * MinimumDamageFraction, RawDamage - Defense) * DamageMultiplier;
	float FinalPoiseDamage = BasePoiseDamage;

	// Blocking: only hits from the front are blocked. A blocked hit costs stamina instead of most
	// of the health and poise; if stamina can't cover it the guard breaks and the hit lands in full.
	if (TargetASC && TargetASC->HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Blocking) && FinalDamage > 0.f)
	{
		const AActor* TargetActor = TargetASC->GetAvatarActor();
		const UAbilitySystemComponent* SourceASC = ExecutionParams.GetSourceAbilitySystemComponent();
		const AActor* SourceActor = SourceASC ? SourceASC->GetAvatarActor() : nullptr;

		bool bFromFront = true;
		if (TargetActor && SourceActor)
		{
			const FVector ToSource = (SourceActor->GetActorLocation() - TargetActor->GetActorLocation()).GetSafeNormal2D();
			bFromFront = FVector::DotProduct(TargetActor->GetActorForwardVector().GetSafeNormal2D(), ToSource) > 0.f;
		}

		if (bFromFront)
		{
			constexpr float BlockedDamageFraction = 0.15f;
			constexpr float BlockedPoiseFraction = 0.25f;
			constexpr float StaminaPerBlockedDamage = 1.2f;

			const float StaminaCost = FinalDamage * StaminaPerBlockedDamage;
			const float CurrentStamina = TargetASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetStaminaAttribute());
			if (CurrentStamina >= StaminaCost)
			{
				FinalDamage *= BlockedDamageFraction;
				FinalPoiseDamage *= BlockedPoiseFraction;
			}
			else
			{
				// Guard break: the shield is knocked aside and the poise hit is doubled.
				FinalPoiseDamage *= 2.f;
			}

			OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UShadowGodsCoreAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, -FMath::Min(StaminaCost, CurrentStamina)));
		}
	}

	if (FinalDamage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UShadowGodsCoreAttributeSet::GetIncomingDamageAttribute(), EGameplayModOp::Additive, FinalDamage));
	}

	if (FinalPoiseDamage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UShadowGodsCoreAttributeSet::GetIncomingPoiseDamageAttribute(), EGameplayModOp::Additive, FinalPoiseDamage));
	}
}
