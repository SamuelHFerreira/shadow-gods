#include "Abilities/GA_ShadowGodsBase.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Core/ShadowGodsPlayerState.h"
#include "ShadowGodsGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace ShadowGodsAbilityCooldowns
{
	// Keyed per character and ability class. Lives here rather than on the ability instance so it
	// is correct regardless of instancing policy and survives the ability being re-granted.
	static TMap<TPair<TWeakObjectPtr<const AActor>, const UClass*>, double>& GetReadyTimes()
	{
		static TMap<TPair<TWeakObjectPtr<const AActor>, const UClass*>, double> ReadyTimes;
		return ReadyTimes;
	}
}

UGA_ShadowGodsBase::UGA_ShadowGodsBase()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	DamageEffectClass = UGE_ShadowGodsDamage::StaticClass();

	// Nothing can be started while dead or reeling from a stagger.
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ShadowGodsGameplayTags::State_Staggered);

	// Any action (attack, block, roll, potion, spell) ends a sprint.
	CancelAbilitiesWithTag.AddTag(ShadowGodsGameplayTags::Ability_Sprint);
}

float UGA_ShadowGodsBase::GetCooldownRemaining(const AShadowGodsCharacterBase* Character, TSubclassOf<UGameplayAbility> AbilityClass)
{
	if (!Character || !AbilityClass || !Character->GetWorld())
	{
		return 0.f;
	}

	const double* ReadyTime = ShadowGodsAbilityCooldowns::GetReadyTimes().Find(TPair<TWeakObjectPtr<const AActor>, const UClass*>(Character, AbilityClass.Get()));
	if (!ReadyTime)
	{
		return 0.f;
	}
	return FMath::Max(0.f, static_cast<float>(*ReadyTime - Character->GetWorld()->GetTimeSeconds()));
}

bool UGA_ShadowGodsBase::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags))
	{
		return false;
	}

	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!ASC)
	{
		return false;
	}

	if (StaminaCost > 0.f && ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetStaminaAttribute()) < 1.f)
	{
		return false;
	}

	if (ManaCost > 0.f && ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetManaAttribute()) < ManaCost)
	{
		return false;
	}

	return true;
}

void UGA_ShadowGodsBase::ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	Super::ApplyCost(Handle, ActorInfo, ActivationInfo);

	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (!ASC || !HasAuthority(&ActivationInfo))
	{
		return;
	}

	if (StaminaCost > 0.f)
	{
		const float Current = ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetStaminaAttribute());
		ASC->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetStaminaAttribute(), FMath::Max(0.f, Current - StaminaCost));
	}

	if (ManaCost > 0.f)
	{
		const float Current = ASC->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetManaAttribute());
		ASC->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetManaAttribute(), FMath::Max(0.f, Current - ManaCost));
	}
}

bool UGA_ShadowGodsBase::CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CheckCooldown(Handle, ActorInfo, OptionalRelevantTags))
	{
		return false;
	}

	const AShadowGodsCharacterBase* Character = ActorInfo ? Cast<AShadowGodsCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
	return GetCooldownRemaining(Character, GetClass()) <= 0.f;
}

void UGA_ShadowGodsBase::ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	Super::ApplyCooldown(Handle, ActorInfo, ActivationInfo);

	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (CooldownSeconds > 0.f && Avatar && Avatar->GetWorld())
	{
		// Drop entries for characters that no longer exist (dead enemies, ended sessions).
		auto& ReadyTimes = ShadowGodsAbilityCooldowns::GetReadyTimes();
		if (ReadyTimes.Num() > 256)
		{
			for (auto It = ReadyTimes.CreateIterator(); It; ++It)
			{
				if (!It.Key().Key.IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}
		ShadowGodsAbilityCooldowns::GetReadyTimes().Add(
			TPair<TWeakObjectPtr<const AActor>, const UClass*>(Avatar, GetClass()),
			Avatar->GetWorld()->GetTimeSeconds() + CooldownSeconds);
	}
}

void UGA_ShadowGodsBase::ApplyDamageToTarget(AActor* TargetActor, float BaseDamage, float BasePoiseDamage) const
{
	if (!TargetActor || !DamageEffectClass)
	{
		return;
	}

	UAbilitySystemComponent* SourceASC = GetAbilitySystemComponentFromActorInfo();
	UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(TargetActor);
	if (!SourceASC || !TargetASC)
	{
		return;
	}

	FGameplayEffectContextHandle ContextHandle = SourceASC->MakeEffectContext();
	ContextHandle.AddSourceObject(GetAvatarActorFromActorInfo());

	const FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(DamageEffectClass, GetAbilityLevel(), ContextHandle);
	if (!SpecHandle.IsValid())
	{
		return;
	}

	const AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	const float DamageMultiplier = Avatar ? Avatar->OutgoingDamageMultiplier : 1.f;
	const float PoiseMultiplier = Avatar ? Avatar->OutgoingPoiseDamageMultiplier : 1.f;

	SpecHandle.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Base, BaseDamage);
	SpecHandle.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_PoiseBase, BasePoiseDamage * PoiseMultiplier);
	SpecHandle.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Multiplier, DamageMultiplier);

	SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);
}

AShadowGodsCharacterBase* UGA_ShadowGodsBase::GetShadowGodsAvatar() const
{
	return Cast<AShadowGodsCharacterBase>(GetAvatarActorFromActorInfo());
}

bool UGA_ShadowGodsBase::AvatarHasTalent(FName TalentID) const
{
	const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	const AShadowGodsPlayerState* PlayerState = Pawn ? Pawn->GetPlayerState<AShadowGodsPlayerState>() : nullptr;
	return PlayerState && PlayerState->HasUnlockedTalent(TalentID);
}

AShadowGodsCharacterBase* UGA_ShadowGodsBase::FindAttackTarget(float MaxDistance, float MinFacingDot) const
{
	AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	UWorld* World = Avatar ? Avatar->GetWorld() : nullptr;
	if (!Avatar || !World)
	{
		return nullptr;
	}

	const FVector Origin = Avatar->GetActorLocation();
	auto IsUsable = [Avatar, &Origin, MaxDistance](AActor* Candidate) -> AShadowGodsCharacterBase*
	{
		AShadowGodsCharacterBase* Character = Cast<AShadowGodsCharacterBase>(Candidate);
		if (Character && Avatar->IsHostileTo(Character) && FVector::Dist(Origin, Character->GetActorLocation()) <= MaxDistance)
		{
			return Character;
		}
		return nullptr;
	};

	if (const AAIController* AIController = Cast<AAIController>(Avatar->GetController()))
	{
		if (AShadowGodsCharacterBase* Focus = IsUsable(AIController->GetFocusActor()))
		{
			return Focus;
		}
	}

	if (const AShadowGodsPlayerCharacter* Player = Cast<AShadowGodsPlayerCharacter>(Avatar))
	{
		if (AShadowGodsCharacterBase* LockedOn = IsUsable(Player->GetLockOnTarget()))
		{
			return LockedOn;
		}
	}

	// Soft lock-on: aim along the camera for players, the body for everyone else.
	FVector Facing = Avatar->GetActorForwardVector();
	if (const AController* Controller = Avatar->GetController(); Controller && Controller->IsPlayerController())
	{
		Facing = FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector();
	}
	Facing = Facing.GetSafeNormal2D();

	AShadowGodsCharacterBase* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<AShadowGodsCharacterBase> It(World); It; ++It)
	{
		AShadowGodsCharacterBase* Candidate = IsUsable(*It);
		if (!Candidate)
		{
			continue;
		}

		const FVector ToCandidate = Candidate->GetActorLocation() - Origin;
		const float Dot = FVector::DotProduct(Facing, ToCandidate.GetSafeNormal2D());
		if (Dot < MinFacingDot)
		{
			continue;
		}

		// Prefer close targets near the centre of view.
		const float Score = ToCandidate.Size() * (2.f - Dot);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Candidate;
		}
	}
	return Best;
}

void UGA_ShadowGodsBase::FaceActor(const AActor* Target) const
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!Avatar || !Target)
	{
		return;
	}

	const FVector ToTarget = (Target->GetActorLocation() - Avatar->GetActorLocation()).GetSafeNormal2D();
	if (!ToTarget.IsNearlyZero())
	{
		Avatar->SetActorRotation(FRotator(0.f, ToTarget.Rotation().Yaw, 0.f));
	}
}

float UGA_ShadowGodsBase::GetWindupScale() const
{
	const AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	return Avatar ? FMath::Max(0.1f, Avatar->AttackWindupScale) : 1.f;
}

float UGA_ShadowGodsBase::GetRecoveryScale() const
{
	const AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	return Avatar ? FMath::Max(0.1f, Avatar->AttackRecoveryScale) : 1.f;
}

void UGA_ShadowGodsBase::SetTelegraph(bool bActive, float Reach, AActor* Target, float Duration)
{
	if (bActive == bTelegraphActive)
	{
		return;
	}
	bTelegraphActive = bActive;

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	AShadowGodsCharacterBase* Avatar = GetShadowGodsAvatar();
	if (!ASC || !Avatar || !Avatar->HasAuthority())
	{
		return;
	}

	if (bActive)
	{
		ASC->AddLooseGameplayTag(ShadowGodsGameplayTags::State_Attacking_Windup, 1, EGameplayTagReplicationState::TagOnly);
		Avatar->TelegraphReach = Reach;
		Avatar->TelegraphTarget = Target;
		Avatar->TelegraphDuration = Duration;
	}
	else
	{
		ASC->RemoveLooseGameplayTag(ShadowGodsGameplayTags::State_Attacking_Windup, 1, EGameplayTagReplicationState::TagOnly);
		Avatar->TelegraphReach = 0.f;
		Avatar->TelegraphTarget = nullptr;
		Avatar->TelegraphDuration = 0.f;
	}
}

void UGA_ShadowGodsBase::EndAbilityFromServer()
{
	if (!IsPredictingClient())
	{
		K2_EndAbility();
	}
}

void UGA_ShadowGodsBase::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	SetTelegraph(false, 0.f, nullptr);
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
