#include "Abilities/GA_ShortTeleportStealth.h"
#include "AbilitySystemComponent.h"
#include "ShadowGodsGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "GameFramework/Character.h"

UGA_ShortTeleportStealth::UGA_ShortTeleportStealth()
{
	StaminaCost = 20.f;
	CooldownSeconds = 4.f;
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Stealth);
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Invulnerable);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
}

void UGA_ShortTeleportStealth::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (ACharacter* Avatar = Cast<ACharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr))
	{
		// Step along the movement input (forward if standing still); sweep so it can't go through walls.
		FVector Direction = Avatar->GetLastMovementInputVector().GetSafeNormal2D();
		if (Direction.IsNearlyZero())
		{
			Direction = Avatar->GetActorForwardVector().GetSafeNormal2D();
		}
		Avatar->SetActorLocation(Avatar->GetActorLocation() + Direction * TeleportDistance, true);
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (StealthEffectClass)
		{
			const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
			ASC->BP_ApplyGameplayEffectToSelf(StealthEffectClass, GetAbilityLevel(), ContextHandle);
		}
	}

	if (UAbilityTask_WaitDelay* WaitTask = UAbilityTask_WaitDelay::WaitDelay(this, StealthSeconds))
	{
		WaitTask->OnFinish.AddDynamic(this, &UGA_ShortTeleportStealth::EndAbilityFromServer);
		WaitTask->ReadyForActivation();
	}
	else
	{
		K2_EndAbility();
	}
}
