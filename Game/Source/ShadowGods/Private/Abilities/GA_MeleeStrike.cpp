#include "Abilities/GA_MeleeStrike.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/EngineTypes.h"

UGA_MeleeStrike::UGA_MeleeStrike()
{
	// Melee strikes are bound to the light-attack input by default; talents can override this.
	InputID = EShadowGodsAbilityInputID::LightAttack;
	StaminaCost = 15.f;
	AIMaxRange = 0.f;

	SetAssetTags(FGameplayTagContainer(ShadowGodsGameplayTags::Ability_Interruptible));
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
}

void UGA_MeleeStrike::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AShadowGodsCharacterBase* Target = FindAttackTarget(AutoTargetDistance, 0.2f);
	CurrentTarget = Target;
	if (Target)
	{
		FaceActor(Target);
	}

	SetTelegraph(true, GetReach() + LungeDistance, Target);

	if (UAbilityTask_WaitDelay* Windup = UAbilityTask_WaitDelay::WaitDelay(this, WindupSeconds * GetWindupScale()))
	{
		Windup->OnFinish.AddDynamic(this, &UGA_MeleeStrike::OnWindupFinished);
		Windup->ReadyForActivation();
	}
	else
	{
		OnWindupFinished();
	}
}

void UGA_MeleeStrike::OnWindupFinished()
{
	SetTelegraph(false, 0.f, nullptr);

	if (bTrackTargetDuringWindup && CurrentTarget.IsValid())
	{
		FaceActor(CurrentTarget.Get());
	}

	if (LungeDistance > 0.f)
	{
		if (AActor* Avatar = GetAvatarActorFromActorInfo())
		{
			constexpr float LungeSeconds = 0.2f;
			if (UAbilityTask_ApplyRootMotionConstantForce* Lunge = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
				this, TEXT("Lunge"), Avatar->GetActorForwardVector(), LungeDistance / LungeSeconds, LungeSeconds,
				false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, true))
			{
				Lunge->ReadyForActivation();
			}
		}
	}

	PerformHit();

	if (UAbilityTask_WaitDelay* Recovery = UAbilityTask_WaitDelay::WaitDelay(this, RecoverySeconds * GetRecoveryScale()))
	{
		Recovery->OnFinish.AddDynamic(this, &UGA_MeleeStrike::OnRecoveryFinished);
		Recovery->ReadyForActivation();
	}
	else
	{
		OnRecoveryFinished();
	}
}

void UGA_MeleeStrike::OnRecoveryFinished()
{
	EndAbilityFromServer();
}

void UGA_MeleeStrike::PerformHit()
{
	AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	if (!Avatar || !Avatar->HasAuthority())
	{
		// Damage is server-authoritative; the predicting client only plays the timing.
		return;
	}

	// With a lunge the hit check travels with the attacker.
	const float EffectiveRange = Range + LungeDistance;
	const FVector TraceCenter = Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * EffectiveRange;

	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));

	TArray<AActor*> IgnoreActors;
	IgnoreActors.Add(Avatar);

	TArray<AActor*> OverlappedActors;
	UKismetSystemLibrary::SphereOverlapActors(Avatar, TraceCenter, Radius, ObjectTypes, nullptr, IgnoreActors, OverlappedActors);

	// Nearest first, so MaxTargets keeps the most relevant hits.
	const FVector Origin = Avatar->GetActorLocation();
	OverlappedActors.Sort([&Origin](const AActor& A, const AActor& B)
	{
		return FVector::DistSquared(A.GetActorLocation(), Origin) < FVector::DistSquared(B.GetActorLocation(), Origin);
	});

	int32 HitCount = 0;
	for (AActor* Target : OverlappedActors)
	{
		if (HitCount >= MaxTargets)
		{
			break;
		}
		if (!Avatar->IsHostileTo(Target))
		{
			continue;
		}
		ApplyDamageToTarget(Target, DamageBase, PoiseDamageBase);
		++HitCount;
	}
}
