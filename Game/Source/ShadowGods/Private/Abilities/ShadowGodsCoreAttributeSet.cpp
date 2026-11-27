#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Net/UnrealNetwork.h"
#include "GameplayEffectExtension.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "ShadowGodsGameplayTags.h"

UShadowGodsCoreAttributeSet::UShadowGodsCoreAttributeSet()
{
	// Sensible engine defaults only - real starting values come from each class's
	// FST_ClassDefinition::StartingAttributesEffect applied at spawn.
	InitHealth(100.f);
	InitMaxHealth(100.f);
	InitStamina(100.f);
	InitMaxStamina(100.f);
	InitPoise(50.f);
	InitMaxPoise(50.f);
	InitMana(0.f);
	InitMaxMana(0.f);
	InitMoveSpeedMultiplier(1.f);
	InitAttackPower(10.f);
	InitDefense(5.f);
}

void UShadowGodsCoreAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, Stamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, MaxStamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, Poise, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, MaxPoise, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, Mana, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, MaxMana, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, MoveSpeedMultiplier, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, AttackPower, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UShadowGodsCoreAttributeSet, Defense, COND_None, REPNOTIFY_Always);
}

void UShadowGodsCoreAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetStaminaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxStamina());
	}
	else if (Attribute == GetPoiseAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxPoise());
	}
	else if (Attribute == GetManaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxMana());
	}
}

void UShadowGodsCoreAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float DamageDone = GetIncomingDamage();
		SetIncomingDamage(0.f);

		if (DamageDone > 0.f)
		{
			SetHealth(FMath::Clamp(GetHealth() - DamageDone, 0.f, GetMaxHealth()));

			if (GetHealth() <= 0.f)
			{
				// Replicated (TagOnly) so clients can react to death - death reactions/ragdoll/
				// respawn flow are out of scope this phase, see GDD non-goals.
				Data.Target.SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Dead, 1, EGameplayTagReplicationState::TagOnly);
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetIncomingPoiseDamageAttribute())
	{
		const float PoiseDamageDone = GetIncomingPoiseDamage();
		SetIncomingPoiseDamage(0.f);

		if (PoiseDamageDone > 0.f)
		{
			const float NewPoise = GetPoise() - PoiseDamageDone;
			SetPoise(FMath::Max(NewPoise, 0.f));

			if (NewPoise <= 0.f)
			{
				// Stagger consumes the poise bar and refills it. Replicated so clients see the
				// stagger hit-reaction; a Blueprint-authored GameplayCue or anim state can key off
				// this tag once character art/animation exists (see GDD non-goals).
				UAbilitySystemComponent& TargetASC = Data.Target;
				TargetASC.SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Staggered, 1, EGameplayTagReplicationState::TagOnly);
				SetPoise(GetMaxPoise());

				// Clear the stagger after a fixed window - without this the tag was never removed
				// and the character stayed staggered forever.
				if (UWorld* World = TargetASC.GetWorld())
				{
					constexpr float StaggerDurationSeconds = 1.0f;
					FTimerHandle StaggerTimer;
					World->GetTimerManager().SetTimer(StaggerTimer, FTimerDelegate::CreateWeakLambda(&TargetASC, [&TargetASC]()
					{
						TargetASC.SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Staggered, 0, EGameplayTagReplicationState::TagOnly);
					}), StaggerDurationSeconds, false);
				}
			}
		}
	}
}

void UShadowGodsCoreAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, Health, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, MaxHealth, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_Stamina(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, Stamina, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_MaxStamina(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, MaxStamina, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_Poise(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, Poise, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_MaxPoise(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, MaxPoise, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_Mana(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, Mana, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_MaxMana(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, MaxMana, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_MoveSpeedMultiplier(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, MoveSpeedMultiplier, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_AttackPower(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, AttackPower, OldValue); }
void UShadowGodsCoreAttributeSet::OnRep_Defense(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UShadowGodsCoreAttributeSet, Defense, OldValue); }
