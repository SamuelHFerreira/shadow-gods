#include "Abilities/GA_BeastformTransform.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"

void UGA_BeastformTransform::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr)
	{
		OriginalScale = Avatar->GetActorScale3D();
		Avatar->SetActorScale3D(OriginalScale * BeastformScaleMultiplier);
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (BeastformEffectClass)
		{
			const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
			const FGameplayEffectSpecHandle SpecHandle = ASC->MakeOutgoingSpec(BeastformEffectClass, GetAbilityLevel(), ContextHandle);
			if (SpecHandle.IsValid())
			{
				SpecHandle.Data->SetDuration(BeastformDurationSeconds, true);
				ActiveBeastformEffectHandle = ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
			}
		}
	}

	// An ability task (not a raw world timer) so the delay is cancelled when the ability ends -
	// a stale timer from an earlier activation could otherwise end a later one early.
	if (UAbilityTask_WaitDelay* WaitTask = UAbilityTask_WaitDelay::WaitDelay(this, BeastformDurationSeconds))
	{
		WaitTask->OnFinish.AddDynamic(this, &UGA_BeastformTransform::EndBeastform);
		WaitTask->ReadyForActivation();
	}
	else
	{
		EndBeastform();
	}
}

void UGA_BeastformTransform::EndBeastform()
{
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		Avatar->SetActorScale3D(OriginalScale);
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (ActiveBeastformEffectHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(ActiveBeastformEffectHandle);
			ActiveBeastformEffectHandle.Invalidate();
		}
	}

	K2_EndAbility();
}
