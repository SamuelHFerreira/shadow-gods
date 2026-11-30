#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Net/UnrealNetwork.h"
#include "GameplayEffectExtension.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "ShadowGodsGameplayTags.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"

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
	else if (Attribute == GetMaxHealthAttribute() || Attribute == GetMaxStaminaAttribute() || Attribute == GetMaxPoiseAttribute() || Attribute == GetMaxManaAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
}

void UShadowGodsCoreAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	AShadowGodsCharacterBase* TargetCharacter = Cast<AShadowGodsCharacterBase>(Data.Target.GetAvatarActor());

	// Whoever caused this effect - the attacking character for damage. Used for kill credit and
	// so enemies hit from outside their sight cone still turn to fight.
	const FGameplayEffectContextHandle& Context = Data.EffectSpec.GetContext();
	const UAbilitySystemComponent* SourceASC = Context.GetOriginalInstigatorAbilitySystemComponent();
	AActor* SourceActor = SourceASC ? SourceASC->GetAvatarActor() : Context.GetEffectCauser();

	if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		// Heals and periodic regen write the base value directly; PreAttributeChange only clamps
		// the current value, so clamp here too or Health could exceed MaxHealth.
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float DamageDone = GetIncomingDamage();
		SetIncomingDamage(0.f);

		const bool bWasAlreadyDead = Data.Target.HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Dead);
		// A yielded enemy is out of the fight: nothing still in flight (a poison tick) hurts it.
		const bool bYielded = Data.Target.HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Yielded);
		if (DamageDone > 0.f && !bWasAlreadyDead && !bYielded)
		{
			SetHealth(FMath::Clamp(GetHealth() - DamageDone, 0.f, GetMaxHealth()));

			if (TargetCharacter)
			{
				TargetCharacter->HandleDamageTaken(SourceActor, DamageDone);
			}

			// An enemy that yields stops at its threshold instead of dying, and counts as defeated.
			AShadowGodsEnemyCharacterBase* Enemy = Cast<AShadowGodsEnemyCharacterBase>(TargetCharacter);
			const float YieldHealth = Enemy ? Enemy->YieldHealthFraction * GetMaxHealth() : 0.f;
			if (Enemy && Enemy->YieldHealthFraction > 0.f && GetHealth() <= YieldHealth)
			{
				SetHealth(YieldHealth);
				Enemy->HandleYield(SourceActor);
			}
			else if (GetHealth() <= 0.f)
			{
				// Replicated (TagOnly) so clients can react to death.
				Data.Target.SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Dead, 1, EGameplayTagReplicationState::TagOnly);
				if (TargetCharacter)
				{
					TargetCharacter->HandleDeath(SourceActor);
				}
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetIncomingPoiseDamageAttribute())
	{
		const float PoiseDamageDone = GetIncomingPoiseDamage();
		SetIncomingPoiseDamage(0.f);

		if (PoiseDamageDone > 0.f && !Data.Target.HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Dead))
		{
			UAbilitySystemComponent& TargetASC = Data.Target;
			if (TargetCharacter && TargetASC.GetWorld())
			{
				TargetCharacter->LastPoiseDamageTime = TargetASC.GetWorld()->GetTimeSeconds();
			}

			const float NewPoise = GetPoise() - PoiseDamageDone;
			SetPoise(FMath::Max(NewPoise, 0.f));

			// A character already reeling can't be re-staggered (no stun-locking).
			if (NewPoise <= 0.f && !TargetASC.HasMatchingGameplayTag(ShadowGodsGameplayTags::State_Staggered))
			{
				// Stagger consumes the poise bar and refills it. Replicated so clients see it.
				TargetASC.SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Staggered, 1, EGameplayTagReplicationState::TagOnly);
				SetPoise(GetMaxPoise());

				if (TargetCharacter)
				{
					TargetCharacter->HandleStaggered();
				}

				// Clear the stagger after a fixed window.
				if (UWorld* World = TargetASC.GetWorld())
				{
					constexpr float StaggerDurationSeconds = 1.2f;
					FTimerHandle StaggerTimer;
					TWeakObjectPtr<UAbilitySystemComponent> WeakASC(&TargetASC);
					World->GetTimerManager().SetTimer(StaggerTimer, FTimerDelegate::CreateWeakLambda(&TargetASC, [WeakASC]()
					{
						if (UAbilitySystemComponent* ASC = WeakASC.Get())
						{
							ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Staggered, 0, EGameplayTagReplicationState::TagOnly);
						}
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
