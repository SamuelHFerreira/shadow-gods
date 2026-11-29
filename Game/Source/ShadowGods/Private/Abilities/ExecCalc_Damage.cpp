#include "Abilities/ExecCalc_Damage.h"
#include "AbilitySystemComponent.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Characters/ShadowGodsCharacterBase.h"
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

FShadowGodsGuardValues UExecCalc_Damage::GetGuardValues(EShadowGodsGuardTier Tier)
{
	switch (Tier)
	{
	case EShadowGodsGuardTier::Shield: return { 0.15f, 0.25f, 1.2f };
	case EShadowGodsGuardTier::Buckler: return { 0.3f, 0.4f, 1.3f };
	case EShadowGodsGuardTier::Weapon:
	default: return { 0.5f, 0.6f, 1.5f };
	}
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
	// of the health and poise - how much gets through depends on what the guard is raised with (a
	// shield best, a weapon worst). If stamina can't cover it the guard breaks and the hit lands in
	// full. A guard raised just before the hit (the perfect-block window) stops it completely.
	if (TargetASC && TargetASC->HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Blocking) && FinalDamage > 0.f)
	{
		AShadowGodsCharacterBase* TargetCharacter = Cast<AShadowGodsCharacterBase>(TargetASC->GetAvatarActor());
		const UAbilitySystemComponent* SourceASC = ExecutionParams.GetSourceAbilitySystemComponent();
		const AActor* SourceActor = SourceASC ? SourceASC->GetAvatarActor() : nullptr;

		bool bFromFront = true;
		if (TargetCharacter && SourceActor)
		{
			const FVector ToSource = (SourceActor->GetActorLocation() - TargetCharacter->GetActorLocation()).GetSafeNormal2D();
			bFromFront = FVector::DotProduct(TargetCharacter->GetActorForwardVector().GetSafeNormal2D(), ToSource) > 0.f;
		}

		if (bFromFront)
		{
			const FShadowGodsGuardValues Guard = UExecCalc_Damage::GetGuardValues(TargetCharacter ? TargetCharacter->GetGuardTier() : EShadowGodsGuardTier::Weapon);
			const bool bPerfect = TargetCharacter && TargetCharacter->IsInPerfectBlockWindow();

			const float StaminaCost = FinalDamage * Guard.StaminaPerDamage * (bPerfect ? PerfectBlockStaminaFraction : 1.f);
			const float CurrentStamina = TargetASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetStaminaAttribute());
			EShadowGodsHitFeedback Feedback = EShadowGodsHitFeedback::Blocked;
			if (bPerfect)
			{
				FinalDamage = 0.f;
				FinalPoiseDamage = 0.f;
				Feedback = EShadowGodsHitFeedback::PerfectBlock;
			}
			else if (CurrentStamina >= StaminaCost)
			{
				FinalDamage *= Guard.DamageFraction;
				FinalPoiseDamage *= Guard.PoiseFraction;
			}
			else
			{
				// Guard break: the guard is knocked aside and the poise hit is doubled.
				FinalPoiseDamage *= 2.f;
				Feedback = EShadowGodsHitFeedback::GuardBreak;
			}

			OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UShadowGodsCoreAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, -FMath::Min(StaminaCost, CurrentStamina)));
			if (TargetCharacter)
			{
				TargetCharacter->ReportHitFeedback(Feedback, SourceActor);
			}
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
