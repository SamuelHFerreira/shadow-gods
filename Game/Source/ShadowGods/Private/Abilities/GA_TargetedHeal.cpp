#include "Abilities/GA_TargetedHeal.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "ShadowGodsGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"

UGA_TargetedHeal::UGA_TargetedHeal()
{
	HealEffectClass = UGE_ShadowGodsHeal::StaticClass();
	SetAssetTags(FGameplayTagContainer(ShadowGodsGameplayTags::Ability_Interruptible));
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
}

void UGA_TargetedHeal::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilityTask_WaitDelay* CastTask = UAbilityTask_WaitDelay::WaitDelay(this, CastSeconds))
	{
		CastTask->OnFinish.AddDynamic(this, &UGA_TargetedHeal::OnCastFinished);
		CastTask->ReadyForActivation();
	}
	else
	{
		OnCastFinished();
	}
}

void UGA_TargetedHeal::OnCastFinished()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC && HealEffectClass && ASC->IsOwnerActorAuthoritative())
	{
		const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
		const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(HealEffectClass, GetAbilityLevel(), ContextHandle);
		if (SpecHandle.IsValid())
		{
			SpecHandle.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Heal_Base, HealAmount);
			ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
		}
	}

	EndAbilityFromServer();
}
