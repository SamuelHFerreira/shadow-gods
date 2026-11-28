#include "AI/Enemies/ShadowGodsEnemy_Beastkin.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Net/UnrealNetwork.h"

namespace ShadowGodsBeastkin
{
	static const FLinearColor PhaseOneColor(0.45f, 0.28f, 0.12f);
	static const FLinearColor PhaseTwoColor(0.7f, 0.08f, 0.05f);
}

AShadowGodsEnemy_Beastkin::AShadowGodsEnemy_Beastkin()
{
	EnemyDisplayName = FText::FromString(TEXT("Beastkin Alpha"));
	EnemyID = TEXT("Enemy_Beastkin_Alpha");
	bIsBoss = true;

	BaseStats.MaxHealth = 420.f;
	BaseStats.MaxPoise = 90.f;
	BaseStats.AttackPower = 12.f;
	BaseStats.Defense = 5.f;
	BaseStats.WalkSpeed = 470.f;

	AttackAbilities.Add(UGA_Enemy_BeastkinClaw::StaticClass());
	AttackAbilities.Add(UGA_Enemy_BeastkinPounce::StaticClass());
	PhaseTwoEffectClass = UGE_PhaseTwo_Beastkin::StaticClass();
	PostAttackPause = FVector2D(0.3f, 0.7f);
	LeashRadius = 4200.f;
	AggroRadius = 1300.f;
	ExperienceReward = 250;
	CurrencyReward = 90;

	GetCapsuleComponent()->SetRelativeScale3D(FVector(1.2f));
	BodyColor = ShadowGodsBeastkin::PhaseOneColor;
	WeaponColor = FLinearColor(0.85f, 0.8f, 0.7f);
}

void AShadowGodsEnemy_Beastkin::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShadowGodsEnemy_Beastkin, bPhaseTwoTriggered);
}

void AShadowGodsEnemy_Beastkin::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && AbilitySystemComponent)
	{
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UShadowGodsCoreAttributeSet::GetHealthAttribute())
			.AddUObject(this, &AShadowGodsEnemy_Beastkin::HandleHealthChanged);
	}
}

void AShadowGodsEnemy_Beastkin::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	if (bPhaseTwoTriggered || IsDead() || GetMaxHealth() <= 0.f)
	{
		return;
	}

	const float HealthPercent = Data.NewValue / GetMaxHealth();
	if (HealthPercent > 0.f && HealthPercent <= PhaseTwoHealthPercentThreshold)
	{
		SetPhaseTwo(true);
	}
}

void AShadowGodsEnemy_Beastkin::SetPhaseTwo(bool bEnable)
{
	if (!HasAuthority() || !AbilitySystemComponent || bEnable == bPhaseTwoTriggered)
	{
		return;
	}
	bPhaseTwoTriggered = bEnable;

	if (bEnable)
	{
		// "Fury Bestial": the buff GE plus a faster tempo, so phase two plays differently instead
		// of only hitting harder (GDD/bestiary.md).
		if (PhaseTwoEffectClass)
		{
			const FGameplayEffectContextHandle ContextHandle = AbilitySystemComponent->MakeEffectContext();
			PhaseTwoEffectHandle = AbilitySystemComponent->BP_ApplyGameplayEffectToSelf(PhaseTwoEffectClass, 1, ContextHandle);
		}
		PhaseOneWindupScale = AttackWindupScale;
		PhaseOneRecoveryScale = AttackRecoveryScale;
		AttackWindupScale *= 0.9f;
		AttackRecoveryScale *= 0.75f;
	}
	else
	{
		if (PhaseTwoEffectHandle.IsValid())
		{
			AbilitySystemComponent->RemoveActiveGameplayEffect(PhaseTwoEffectHandle);
			PhaseTwoEffectHandle.Invalidate();
		}
		AttackWindupScale = PhaseOneWindupScale;
		AttackRecoveryScale = PhaseOneRecoveryScale;
	}

	OnRep_PhaseTwo();
}

void AShadowGodsEnemy_Beastkin::OnRep_PhaseTwo()
{
	SetBodyColor(bPhaseTwoTriggered ? ShadowGodsBeastkin::PhaseTwoColor : ShadowGodsBeastkin::PhaseOneColor);
}

void AShadowGodsEnemy_Beastkin::ResetEncounterState()
{
	SetPhaseTwo(false);
	Super::ResetEncounterState();
}
