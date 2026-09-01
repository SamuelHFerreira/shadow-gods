#include "Abilities/GA_TemporaryFlight.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

void UGA_TemporaryFlight::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (Character && Character->GetCharacterMovement())
	{
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	}

	if (UWorld* World = GetWorld())
	{
		FTimerHandle TimerHandle;
		const FTimerDelegate Delegate = FTimerDelegate::CreateUObject(this, &UGA_TemporaryFlight::EndFlight);
		World->GetTimerManager().SetTimer(TimerHandle, Delegate, FlightDurationSeconds, false);
	}
	else
	{
		EndFlight();
	}
}

void UGA_TemporaryFlight::EndFlight()
{
	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		if (Character->GetCharacterMovement())
		{
			Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}

	K2_EndAbility();
}
