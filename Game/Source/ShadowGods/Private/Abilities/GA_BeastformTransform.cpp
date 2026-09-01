#include "Abilities/GA_BeastformTransform.h"
#include "AbilitySystemComponent.h"
#include "TimerManager.h"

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

	if (UWorld* World = GetWorld())
	{
		FTimerHandle TimerHandle;
		const FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &UGA_BeastformTransform::EndBeastform);
		World->GetTimerManager().SetTimer(TimerHandle, Delegate, BeastformDurationSeconds, false);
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
