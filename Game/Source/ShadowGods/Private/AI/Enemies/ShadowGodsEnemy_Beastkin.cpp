#include "AI/Enemies/ShadowGodsEnemy_Beastkin.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "AbilitySystemComponent.h"

AShadowGodsEnemy_Beastkin::AShadowGodsEnemy_Beastkin()
{
	EnemyDisplayName = FText::FromString(TEXT("Beastkin Alpha"));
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
	if (bPhaseTwoTriggered || !AbilitySystemComponent || !PhaseTwoEffectClass)
	{
		return;
	}

	const UShadowGodsCoreAttributeSet* Attributes = AbilitySystemComponent->GetSet<UShadowGodsCoreAttributeSet>();
	if (!Attributes || Attributes->GetMaxHealth() <= 0.f)
	{
		return;
	}

	const float HealthPercent = Data.NewValue / Attributes->GetMaxHealth();
	if (HealthPercent <= PhaseTwoHealthPercentThreshold)
	{
		bPhaseTwoTriggered = true;

		const FGameplayEffectContextHandle ContextHandle = AbilitySystemComponent->MakeEffectContext();
		AbilitySystemComponent->BP_ApplyGameplayEffectToSelf(PhaseTwoEffectClass, 1, ContextHandle);
	}
}
