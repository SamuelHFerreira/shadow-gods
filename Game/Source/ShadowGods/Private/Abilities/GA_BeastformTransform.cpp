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
		bTransformed = true;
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
	EndAbilityFromServer();
}

void UGA_BeastformTransform::RevertBeastform()
{
	if (bTransformed)
	{
		if (AActor* Avatar = GetAvatarActorFromActorInfo())
		{
			Avatar->SetActorScale3D(OriginalScale);
		}
		bTransformed = false;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (ActiveBeastformEffectHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(ActiveBeastformEffectHandle);
			ActiveBeastformEffectHandle.Invalidate();
		}
	}
}

void UGA_BeastformTransform::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// Reverting here (not only on the timer) means a cancel - death, stagger, respawn - can never
	// leave the character scaled up with a permanent buff.
	RevertBeastform();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
