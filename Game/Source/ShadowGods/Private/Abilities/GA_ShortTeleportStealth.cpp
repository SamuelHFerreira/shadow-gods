#include "Abilities/GA_ShortTeleportStealth.h"
#include "AbilitySystemComponent.h"

void UGA_ShortTeleportStealth::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr)
	{
		const FVector NewLocation = Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * TeleportDistance;
		Avatar->SetActorLocation(NewLocation, true);
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (StealthEffectClass)
		{
			const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
			ASC->BP_ApplyGameplayEffectToSelf(StealthEffectClass, GetAbilityLevel(), ContextHandle);
		}
	}

	K2_EndAbility();
}
