#include "Abilities/GA_DivineWard.h"
#include "AbilitySystemComponent.h"
#include "ShadowGodsGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"

UGA_DivineWard::UGA_DivineWard()
{
	// The ward is the ability itself: while it is active its owner holds State.Invulnerable.
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Invulnerable);
}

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

	if (UAbilityTask_WaitDelay* WaitTask = UAbilityTask_WaitDelay::WaitDelay(this, WardDurationSeconds))
	{
		WaitTask->OnFinish.AddDynamic(this, &UGA_DivineWard::EndAbilityFromServer);
		WaitTask->ReadyForActivation();
	}
	else
	{
		K2_EndAbility();
	}
}
