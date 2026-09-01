#include "Abilities/GA_RangedBolt.h"
#include "Kismet/KismetSystemLibrary.h"

void UGA_RangedBolt::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (Avatar)
	{
		const FVector Start = Avatar->GetActorLocation();
		const FVector End = Start + Avatar->GetActorForwardVector() * Range;

		TArray<AActor*> IgnoreActors;
		IgnoreActors.Add(Avatar);

		FHitResult Hit;
		const bool bHit = UKismetSystemLibrary::LineTraceSingle(
			Avatar, Start, End, UEngineTypes::ConvertToTraceType(ECC_Visibility),
			false, IgnoreActors, EDrawDebugTrace::None, Hit, true);

		if (bHit && Hit.GetActor())
		{
			ApplyDamageToTarget(Hit.GetActor(), DamageBase, 0.f);
		}
	}

	K2_EndAbility();
}
