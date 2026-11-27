#include "Abilities/GA_SummonAlly.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

void UGA_SummonAlly::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	UWorld* World = GetWorld();

	// LocalPredicted abilities also run on the owning client; only the server may spawn the
	// replicated summon, otherwise the client gets a non-replicated ghost copy.
	if (Avatar && World && SummonClass && HasAuthority(&ActivationInfo))
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = Avatar;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

		const FVector SpawnLocation = Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * SummonOffsetDistance;
		if (APawn* Summoned = World->SpawnActor<APawn>(SummonClass, SpawnLocation, Avatar->GetActorRotation(), SpawnParams))
		{
			FTimerHandle DestroyTimerHandle;
			World->GetTimerManager().SetTimer(DestroyTimerHandle, FTimerDelegate::CreateWeakLambda(Summoned, [Summoned]()
			{
				if (IsValid(Summoned))
				{
					Summoned->Destroy();
				}
			}), SummonDurationSeconds, false);
		}
	}

	K2_EndAbility();
}
