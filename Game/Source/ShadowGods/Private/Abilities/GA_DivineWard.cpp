#include "Abilities/GA_DivineWard.h"
#include "AbilitySystemComponent.h"

void UGA_DivineWard::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (WardEffectClass)
		{
			const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
			ASC->BP_ApplyGameplayEffectToSelf(WardEffectClass, GetAbilityLevel(), ContextHandle);
		}
	}

	K2_EndAbility();
}
