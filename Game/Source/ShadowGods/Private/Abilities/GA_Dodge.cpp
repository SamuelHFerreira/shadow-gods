#include "Abilities/GA_Dodge.h"
#include "AbilitySystemComponent.h"
#include "ShadowGodsGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UGA_Dodge::UGA_Dodge()
{
	InputID = EShadowGodsAbilityInputID::Dodge;
	StaminaCost = 25.f;

	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);

	// Rolling drops the guard.
	CancelAbilitiesWithTag.AddTag(ShadowGodsGameplayTags::State_Blocking);
}

void UGA_Dodge::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC && IFrameEffectClass)
	{
		const FGameplayEffectContextHandle ContextHandle = ASC->MakeEffectContext();
		ASC->BP_ApplyGameplayEffectToSelf(IFrameEffectClass, GetAbilityLevel(), ContextHandle);
	}
	SetInvulnerable(true);

	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		FVector Direction = Character->GetLastMovementInputVector().GetSafeNormal2D();
		if (Direction.IsNearlyZero())
		{
			Direction = -Character->GetActorForwardVector().GetSafeNormal2D();
		}

		const float Duration = FMath::Max(0.1f, DodgeDurationSeconds * 0.8f);
		if (UAbilityTask_ApplyRootMotionConstantForce* Roll = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
			this, TEXT("DodgeRoll"), Direction, DodgeDistance / Duration, Duration,
			false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, true))
		{
			Roll->ReadyForActivation();
		}
	}

	if (UAbilityTask_WaitDelay* IFrames = UAbilityTask_WaitDelay::WaitDelay(this, IFrameSeconds))
	{
		IFrames->OnFinish.AddDynamic(this, &UGA_Dodge::OnIFramesFinished);
		IFrames->ReadyForActivation();
	}

	// An ability task (not a raw world timer) so the delay is cancelled when the ability ends -
	// a stale timer from an earlier activation could otherwise end a later one early.
	if (UAbilityTask_WaitDelay* WaitTask = UAbilityTask_WaitDelay::WaitDelay(this, DodgeDurationSeconds))
	{
		WaitTask->OnFinish.AddDynamic(this, &UGA_Dodge::EndAbilityFromServer);
		WaitTask->ReadyForActivation();
	}
	else
	{
		K2_EndAbility();
	}
}

void UGA_Dodge::OnIFramesFinished()
{
	SetInvulnerable(false);
}

void UGA_Dodge::SetInvulnerable(bool bInvulnerable)
{
	if (bInvulnerable == bInvulnerableApplied)
	{
		return;
	}
	bInvulnerableApplied = bInvulnerable;

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || !ASC->IsOwnerActorAuthoritative())
	{
		return;
	}

	if (bInvulnerable)
	{
		ASC->AddLooseGameplayTag(ShadowGodsGameplayTags::State_Invulnerable, 1, EGameplayTagReplicationState::TagOnly);
	}
	else
	{
		ASC->RemoveLooseGameplayTag(ShadowGodsGameplayTags::State_Invulnerable, 1, EGameplayTagReplicationState::TagOnly);
	}
}

void UGA_Dodge::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	SetInvulnerable(false);
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
