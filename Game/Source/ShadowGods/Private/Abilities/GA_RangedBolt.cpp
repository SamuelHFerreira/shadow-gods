#include "Abilities/GA_RangedBolt.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

UGA_RangedBolt::UGA_RangedBolt()
{
	StaminaCost = 10.f;
	SetAssetTags(FGameplayTagContainer(ShadowGodsGameplayTags::Ability_Interruptible));
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Casting);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
}

void UGA_RangedBolt::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	AShadowGodsCharacterBase* Target = FindAttackTarget(Range, 0.5f);
	CurrentTarget = Target;
	if (Target)
	{
		FaceActor(Target);
	}
	if (Avatar)
	{
		LockedAimDirection = Target
			? (Target->GetActorLocation() - Avatar->GetActorLocation()).GetSafeNormal()
			: Avatar->GetActorForwardVector();
	}

	SetTelegraph(true, Range, Target, CastSeconds * GetWindupScale());

	if (UAbilityTask_WaitDelay* CastTask = UAbilityTask_WaitDelay::WaitDelay(this, CastSeconds * GetWindupScale()))
	{
		CastTask->OnFinish.AddDynamic(this, &UGA_RangedBolt::OnCastFinished);
		CastTask->ReadyForActivation();
	}
	else
	{
		OnCastFinished();
	}
}

void UGA_RangedBolt::OnCastFinished()
{
	SetTelegraph(false, 0.f, nullptr);

	AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (Avatar && World && Avatar->HasAuthority())
	{
		FVector Direction = LockedAimDirection;
		if (bReaimOnRelease && CurrentTarget.IsValid())
		{
			Direction = (CurrentTarget->GetActorLocation() - Avatar->GetActorLocation()).GetSafeNormal();
			FaceActor(CurrentTarget.Get());
		}

		const FVector Start = Avatar->GetActorLocation() + Direction * 60.f;
		const FVector End = Start + Direction * Range;

		// Object-type sweep: the Pawn collision profile ignores the Visibility channel, so a
		// channel trace would never hit a character.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ShadowGodsRangedBolt), false, Avatar);
		FCollisionObjectQueryParams ObjectParams;
		ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
		ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
		ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);

		TArray<FHitResult> Hits;
		World->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, ObjectParams, FCollisionShape::MakeSphere(BoltRadius), Params);
		Hits.Sort([](const FHitResult& A, const FHitResult& B) { return A.Distance < B.Distance; });

		// Hit the first hostile; a wall (anything that isn't a character) stops the bolt.
		for (const FHitResult& Hit : Hits)
		{
			AActor* HitActor = Hit.GetActor();
			if (Avatar->IsHostileTo(HitActor))
			{
				ApplyDamageToTarget(HitActor, DamageBase, PoiseDamageBase);
				break;
			}
			if (HitActor && !Cast<AShadowGodsCharacterBase>(HitActor))
			{
				break;
			}
		}
	}

	if (UAbilityTask_WaitDelay* Recovery = UAbilityTask_WaitDelay::WaitDelay(this, RecoverySeconds * GetRecoveryScale()))
	{
		Recovery->OnFinish.AddDynamic(this, &UGA_RangedBolt::OnRecoveryFinished);
		Recovery->ReadyForActivation();
	}
	else
	{
		OnRecoveryFinished();
	}
}

void UGA_RangedBolt::OnRecoveryFinished()
{
	EndAbilityFromServer();
}
