#include "Abilities/GA_GuardStance.h"
#include "AbilitySystemComponent.h"
#include "ShadowGodsGameplayTags.h"

UGA_GuardStance::UGA_GuardStance()
{
	InputID = EShadowGodsAbilityInputID::Block;
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Blocking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
}

void UGA_GuardStance::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (GuardEffectClass)
		{
			const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
			const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(GuardEffectClass, GetAbilityLevel(), ContextHandle);
			if (SpecHandle.IsValid())
			{
				ActiveGuardEffectHandle = ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
			}
		}
	}

	// Stays active until InputReleased - see EndAbility for cleanup.
}

void UGA_GuardStance::InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputReleased(Handle, ActorInfo, ActivationInfo);
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_GuardStance::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (ActiveGuardEffectHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(ActiveGuardEffectHandle);
			ActiveGuardEffectHandle.Invalidate();
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
