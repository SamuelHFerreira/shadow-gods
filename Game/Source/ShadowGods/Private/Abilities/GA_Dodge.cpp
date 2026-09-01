#include "Abilities/GA_Dodge.h"
#include "AbilitySystemComponent.h"
#include "TimerManager.h"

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

	if (UWorld* World = GetWorld())
	{
		FTimerHandle TimerHandle;
		const FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &UGA_Dodge::K2_EndAbility);
		World->GetTimerManager().SetTimer(TimerHandle, Delegate, DodgeDurationSeconds, false);
	}
	else
	{
		K2_EndAbility();
	}
}
