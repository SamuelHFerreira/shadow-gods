#include "Abilities/GA_ThrownFlask.h"
#include "Art/ShadowGodsImpactFlash.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

UGA_ThrownFlask::UGA_ThrownFlask()
{
	StaminaCost = 15.f;
	SetAssetTags(FGameplayTagContainer(ShadowGodsGameplayTags::Ability_Interruptible));
	ActivationOwnedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dodging);
}

void UGA_ThrownFlask::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	AShadowGodsCharacterBase* Target = FindAttackTarget(Range, 0.3f);
	if (Target)
	{
		FaceActor(Target);
	}
	if (Avatar)
	{
		LandingSpot = Target ? Target->GetActorLocation() : Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * Range * 0.7f;
	}

	if (UAbilityTask_WaitDelay* Throw = UAbilityTask_WaitDelay::WaitDelay(this, ThrowSeconds * GetWindupScale()))
	{
		Throw->OnFinish.AddDynamic(this, &UGA_ThrownFlask::OnThrown);
		Throw->ReadyForActivation();
	}
	else
	{
		OnThrown();
	}
}

void UGA_ThrownFlask::OnThrown()
{
	if (UAbilityTask_WaitDelay* Fuse = UAbilityTask_WaitDelay::WaitDelay(this, FuseSeconds))
	{
		Fuse->OnFinish.AddDynamic(this, &UGA_ThrownFlask::OnBurst);
		Fuse->ReadyForActivation();
	}
	else
	{
		OnBurst();
	}
}

void UGA_ThrownFlask::OnBurst()
{
	AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (Avatar && World)
	{
		// The burst (cosmetic; on the machines running the ability).
		AShadowGodsImpactFlash::SpawnAt(World, LandingSpot, Avatar->GetActorLocation() - LandingSpot, EShadowGodsHitFeedback::GuardBreak);

		if (Avatar->HasAuthority())
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(ShadowGodsThrownFlask), false, Avatar);
			TArray<FOverlapResult> Overlaps;
			World->OverlapMultiByObjectType(Overlaps, LandingSpot, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(BlastRadius), Params);
			TSet<AActor*> Hit;
			for (const FOverlapResult& Overlap : Overlaps)
			{
				AActor* Victim = Overlap.GetActor();
				if (Victim && !Hit.Contains(Victim) && Avatar->IsHostileTo(Victim))
				{
					Hit.Add(Victim);
					ApplyDamageToTarget(Victim, DamageBase, PoiseDamageBase);
				}
			}
		}
	}
	EndAbilityFromServer();
}
