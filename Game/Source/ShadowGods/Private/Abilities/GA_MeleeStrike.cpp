#include "Abilities/GA_MeleeStrike.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "ShadowGodsGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Engine/EngineTypes.h"

namespace ShadowGodsMelee
{
	// Rogue passives (DT_Talents.csv) that modify every melee strike once learned.
	static const FName BackstabTalentID(TEXT("Talent_Rog_Backstab"));
	static const FName PoisonBladeTalentID(TEXT("Talent_Rog_PoisonBlade"));
	static constexpr float BackstabMultiplier = 1.75f;
	static constexpr int32 MaxPoisonStacks = 3;
}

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

	SetTelegraph(true, GetReach() + LungeDistance, Target, WindupSeconds * GetWindupScale());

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

	const bool bBackstab = AvatarHasTalent(ShadowGodsMelee::BackstabTalentID);
	const bool bPoison = AvatarHasTalent(ShadowGodsMelee::PoisonBladeTalentID);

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

		// Talent_Rog_Backstab: a strike from behind the target hits much harder.
		float Damage = DamageBase;
		const FVector TargetToAttacker = (Avatar->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
		const bool bFromBehind = FVector::DotProduct(Target->GetActorForwardVector().GetSafeNormal2D(), TargetToAttacker) < -0.2f;
		if (bFromBehind && bBackstab)
		{
			Damage *= ShadowGodsMelee::BackstabMultiplier;
		}
		ApplyDamageToTarget(Target, Damage, PoiseDamageBase);

		// Talent_Rog_PoisonBlade: each hit adds a short poison, up to three at once.
		UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
		UAbilitySystemComponent* SourceASC = GetAbilitySystemComponentFromActorInfo();
		if (bPoison && TargetASC && SourceASC && TargetASC->GetGameplayEffectCount(UGE_Rogue_Poison::StaticClass(), nullptr) < ShadowGodsMelee::MaxPoisonStacks)
		{
			FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
			Context.AddSourceObject(Avatar);
			const FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(UGE_Rogue_Poison::StaticClass(), 1, Context);
			if (Spec.IsValid())
			{
				SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
			}
		}
		++HitCount;
	}
}
