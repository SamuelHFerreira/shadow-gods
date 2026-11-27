#include "Abilities/GA_Dodge.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"

UGA_Dodge::UGA_Dodge()
{
	InputID = EShadowGodsAbilityInputID::Dodge;
}

void UGA_Dodge::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (IFrameEffectClass)
		{
			const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
			ASC->BP_ApplyGameplayEffectToSelf(IFrameEffectClass, GetAbilityLevel(), ContextHandle);
		}
	}

	// An ability task (not a raw world timer) so the delay is cancelled when the ability ends -
	// a stale timer from an earlier activation could otherwise end a later one early.
	if (UAbilityTask_WaitDelay* WaitTask = UAbilityTask_WaitDelay::WaitDelay(this, DodgeDurationSeconds))
	{
		WaitTask->OnFinish.AddDynamic(this, &UGA_Dodge::K2_EndAbility);
		WaitTask->ReadyForActivation();
	}
	else
	{
		K2_EndAbility();
	}
}
