#include "AI/ShadowGodsAIControllerBase.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "Core/ShadowGodsGameMode.h"
#include "Core/ShadowGodsGameState.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Navigation/PathFollowingComponent.h"
#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsAIBlackboardKeys
{
	static const FName TargetActor(TEXT("TargetActor"));
	static const FName IsEngaged(TEXT("IsEngaged"));
}

namespace ShadowGodsAITuning
{
	/** Allies of the same encounter within this distance join a fight. */
	static constexpr float GroupAggroRadius = 900.f;
	/** Close enough to notice a player even without line of sight (hearing footsteps). */
	static constexpr float ProximityAggroRadius = 300.f;
	static constexpr float HomeArrivalRadius = 150.f;
}

AShadowGodsAIControllerBase::AShadowGodsAIControllerBase()
{
	PrimaryActorTick.bCanEverTick = true;

	PerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("PerceptionComponent"));
	SetPerceptionComponent(*PerceptionComponent);

	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = 1500.f;
	SightConfig->LoseSightRadius = 2000.f;
	SightConfig->PeripheralVisionAngleDegrees = 90.f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	PerceptionComponent->ConfigureSense(*SightConfig);
	PerceptionComponent->SetDominantSense(SightConfig->GetSenseImplementation());
	PerceptionComponent->OnTargetPerceptionUpdated.AddDynamic(this, &AShadowGodsAIControllerBase::OnTargetPerceptionUpdated);
}

void AShadowGodsAIControllerBase::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	bUseNativeBrain = BehaviorTreeAsset == nullptr;
	if (BehaviorTreeAsset)
	{
		RunBehaviorTree(BehaviorTreeAsset);
	}

	if (AShadowGodsCharacterBase* PossessedCharacter = Cast<AShadowGodsCharacterBase>(InPawn))
	{
		PossessedCharacter->OnDamaged.AddUObject(this, &AShadowGodsAIControllerBase::HandlePawnDamaged);
	}
	SetBrainState(EShadowGodsAIState::Idle);
}

void AShadowGodsAIControllerBase::OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	// Only player-controlled pawns are aggro targets; enemies otherwise "see" each other because
	// there is no team setup on the perception side.
	const APawn* SensedPawn = Cast<APawn>(Actor);
	if (!SensedPawn || !SensedPawn->IsPlayerControlled())
	{
		return;
	}

	if (bUseNativeBrain)
	{
		// The native brain does its own distance + line-of-sight checks (FindVisibleTarget); sight
		// perception only wakes it up early.
		const AShadowGodsEnemyCharacterBase* Enemy = Cast<AShadowGodsEnemyCharacterBase>(GetPawn());
		if (Stimulus.WasSuccessfullySensed() && Enemy && BrainState == EShadowGodsAIState::Idle)
		{
			NextScanTime = 0.0;
		}
		return;
	}

	if (Stimulus.WasSuccessfullySensed())
	{
		SetEngaged(true, Actor);
		return;
	}

	// Losing sight of some other player must not drop aggro on the current target.
	const UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB || BB->GetValueAsObject(ShadowGodsAIBlackboardKeys::TargetActor) == Actor)
	{
		SetEngaged(false, nullptr);
	}
}

void AShadowGodsAIControllerBase::HandlePawnDamaged(AShadowGodsCharacterBase* Victim, AActor* DamageInstigator, float Damage)
{
	AShadowGodsCharacterBase* Attacker = Cast<AShadowGodsCharacterBase>(DamageInstigator);
	if (bUseNativeBrain && Victim && Attacker && Victim->IsHostileTo(Attacker)
		&& (BrainState == EShadowGodsAIState::Idle || BrainState == EShadowGodsAIState::ReturningHome || !Target.IsValid()))
	{
		EngageTarget(Attacker);
	}
}

void AShadowGodsAIControllerBase::SetEngaged(bool bEngaged, AActor* NewTarget)
{
	if (UBlackboardComponent* BB = GetBlackboardComponent())
	{
		BB->SetValueAsBool(ShadowGodsAIBlackboardKeys::IsEngaged, bEngaged);
		if (bEngaged)
		{
			BB->SetValueAsObject(ShadowGodsAIBlackboardKeys::TargetActor, NewTarget);
		}
		else
		{
			BB->ClearValue(ShadowGodsAIBlackboardKeys::TargetActor);
		}
	}

	const IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(GetPawn());
	UAbilitySystemComponent* ASC = AbilityInterface ? AbilityInterface->GetAbilitySystemComponent() : nullptr;
	if (!ASC)
	{
		return;
	}

	// Set (not add) counts: perception fires repeatedly, and Add would stack counts so a single
	// Remove never cleared the tag. UE 5.8 removed Add/RemoveReplicatedLooseGameplayTag; the
	// replicated variant is the EGameplayTagReplicationState parameter.
	ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::Combat_AggroState_Engaged, bEngaged ? 1 : 0, EGameplayTagReplicationState::TagOnly);
	ASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::Combat_AggroState_Idle, bEngaged ? 0 : 1, EGameplayTagReplicationState::TagOnly);
}

void AShadowGodsAIControllerBase::SetBrainState(EShadowGodsAIState NewState)
{
	if (BrainState == NewState)
	{
		return;
	}
	BrainState = NewState;
	StateEnteredAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void AShadowGodsAIControllerBase::EngageTarget(AShadowGodsCharacterBase* NewTarget)
{
	AShadowGodsEnemyCharacterBase* Enemy = Cast<AShadowGodsEnemyCharacterBase>(GetPawn());
	if (!Enemy || !NewTarget || !Enemy->IsHostileTo(NewTarget) || Target.Get() == NewTarget)
	{
		return;
	}

	Target = NewTarget;
	SetFocus(NewTarget);
	SetEngaged(true, NewTarget);
	SetBrainState(EShadowGodsAIState::Engaged);

	// Pack behaviour: idle allies of the same encounter join in.
	if (!Enemy->EncounterID.IsNone())
	{
		for (TActorIterator<AShadowGodsEnemyCharacterBase> It(GetWorld()); It; ++It)
		{
			AShadowGodsEnemyCharacterBase* Ally = *It;
			if (Ally == Enemy || Ally->IsDead() || Ally->EncounterID != Enemy->EncounterID
				|| FVector::Dist(Ally->GetActorLocation(), Enemy->GetActorLocation()) > ShadowGodsAITuning::GroupAggroRadius)
			{
				continue;
			}
			AShadowGodsAIControllerBase* AllyController = Cast<AShadowGodsAIControllerBase>(Ally->GetController());
			if (AllyController && AllyController->BrainState == EShadowGodsAIState::Idle)
			{
				AllyController->EngageTarget(NewTarget);
			}
		}
	}
}

void AShadowGodsAIControllerBase::ResetAggro(bool bHealOnArrival)
{
	bHealWhenHome = bHealOnArrival;
	Target.Reset();
	ClearFocus(EAIFocusPriority::Gameplay);
	SetEngaged(false, nullptr);
	SetBrainState(EShadowGodsAIState::ReturningHome);
	NextRepathTime = 0.0;
}

void AShadowGodsAIControllerBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bUseNativeBrain && HasAuthority())
	{
		TickBrain(DeltaSeconds);
	}
}

void AShadowGodsAIControllerBase::TickBrain(float DeltaSeconds)
{
	AShadowGodsEnemyCharacterBase* Enemy = Cast<AShadowGodsEnemyCharacterBase>(GetPawn());
	UWorld* World = GetWorld();
	if (!Enemy || !World || Enemy->IsDead())
	{
		return;
	}

	const double Now = World->GetTimeSeconds();

	if (Enemy->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered))
	{
		StopMovement();
		return;
	}

	const bool bBusy = Enemy->HasGameplayTag(ShadowGodsGameplayTags::State_Attacking) || Enemy->HasGameplayTag(ShadowGodsGameplayTags::State_Casting);
	if (bBusy)
	{
		SetBrainState(EShadowGodsAIState::Attacking);
		return;
	}
	if (BrainState == EShadowGodsAIState::Attacking)
	{
		const float Pause = FMath::FRandRange(Enemy->PostAttackPause.X, Enemy->PostAttackPause.Y) * Enemy->AttackRecoveryScale;
		RecoverUntil = Now + Pause;
		StrafeSign = FMath::RandBool() ? 1.f : -1.f;
		SetBrainState(EShadowGodsAIState::Recovering);
	}

	AShadowGodsCharacterBase* CurrentTarget = Target.Get();
	if (CurrentTarget)
	{
		const FVector Home = Enemy->GetHomeLocation();
		// Stealth breaks pursuit, not a fight at arm's length - otherwise Shadow Step would reset
		// (and fully heal) any enemy on demand.
		const bool bTargetLost = CurrentTarget->IsDead()
			|| (CurrentTarget->HasGameplayTag(ShadowGodsGameplayTags::State_Stealth) && FVector::Dist(CurrentTarget->GetActorLocation(), Enemy->GetActorLocation()) > 900.f);
		const bool bLeashed = FVector::Dist(Enemy->GetActorLocation(), Home) > Enemy->LeashRadius
			|| FVector::Dist(CurrentTarget->GetActorLocation(), Home) > Enemy->LeashRadius * 1.2f;
		if (bTargetLost || bLeashed)
		{
			ResetAggro(!Enemy->bIsBoss);
			CurrentTarget = nullptr;
		}
	}
	else if (BrainState == EShadowGodsAIState::Engaged || BrainState == EShadowGodsAIState::Recovering)
	{
		ResetAggro(!Enemy->bIsBoss);
	}

	if (BrainState != EShadowGodsAIState::Engaged)
	{
		Enemy->AISpeedMultiplier = 1.f;
	}

	switch (BrainState)
	{
	case EShadowGodsAIState::Idle:
		if (Now >= NextScanTime)
		{
			NextScanTime = Now + 0.25;
			if (AShadowGodsCharacterBase* Found = FindVisibleTarget(Enemy))
			{
				EngageTarget(Found);
			}
		}
		break;

	case EShadowGodsAIState::ReturningHome:
	{
		const FVector Home = Enemy->GetHomeLocation();
		if (FVector::Dist2D(Enemy->GetActorLocation(), Home) <= ShadowGodsAITuning::HomeArrivalRadius)
		{
			StopMovement();
			if (bHealWhenHome)
			{
				Enemy->RestoreVitals();
			}
			SetBrainState(EShadowGodsAIState::Idle);
		}
		else
		{
			MoveTowards(Home, ShadowGodsAITuning::HomeArrivalRadius * 0.5f);
		}
		break;
	}

	case EShadowGodsAIState::Recovering:
		if (Now < RecoverUntil && CurrentTarget)
		{
			Strafe(CurrentTarget, DeltaSeconds);
			break;
		}
		SetBrainState(EShadowGodsAIState::Engaged);
		[[fallthrough]]; // act this frame

	case EShadowGodsAIState::Engaged:
		if (CurrentTarget)
		{
			TickEngaged(Enemy, CurrentTarget);
		}
		break;

	case EShadowGodsAIState::Attacking:
	default:
		break;
	}
}

void AShadowGodsAIControllerBase::TickEngaged(AShadowGodsEnemyCharacterBase* Enemy, AShadowGodsCharacterBase* CurrentTarget)
{
	SetFocus(CurrentTarget);

	const FVector EnemyLocation = Enemy->GetActorLocation();
	const FVector TargetLocation = CurrentTarget->GetActorLocation();
	const float Distance = FVector::Dist2D(EnemyLocation, TargetLocation);

	if (TryStartAttack(Enemy, CurrentTarget, Distance))
	{
		StopMovement();
		SetBrainState(EShadowGodsAIState::Attacking);
		return;
	}

	const float DeltaSeconds = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	if (Enemy->PreferredRange > 0.f)
	{
		const bool bCanSee = HasLineOfSight(CurrentTarget);
		if (Distance < Enemy->PreferredRange * 0.55f)
		{
			const FVector Away = (EnemyLocation - TargetLocation).GetSafeNormal2D();
			MoveTowards(EnemyLocation + Away * 500.f, 50.f);
		}
		else if (Distance > Enemy->PreferredRange * 1.25f || !bCanSee)
		{
			MoveTowards(TargetLocation, Enemy->PreferredRange * 0.8f);
		}
		else
		{
			Strafe(CurrentTarget, DeltaSeconds);
		}
		return;
	}

	const float EngageDistance = GetMeleeEngageDistance(Enemy);
	// Melee enemies sprint after a target that opens a gap, so backpedalling out of reach (kiting)
	// isn't a free win against slow walkers like the Wight.
	constexpr float SprintDistance = 650.f;
	constexpr float SprintMultiplier = 1.7f;
	Enemy->AISpeedMultiplier = Distance > SprintDistance ? SprintMultiplier : 1.f;
	if (Distance > EngageDistance)
	{
		MoveTowards(TargetLocation, EngageDistance * 0.7f);
	}
	else
	{
		// In reach but no attack available (token held by another enemy, or on cooldown): circle.
		Strafe(CurrentTarget, DeltaSeconds);
	}
}

float AShadowGodsAIControllerBase::GetMeleeEngageDistance(const AShadowGodsEnemyCharacterBase* Enemy) const
{
	float MaxRange = 0.f;
	if (const UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent())
	{
		for (const FGameplayAbilitySpecHandle& Handle : Enemy->GetAttackAbilityHandles())
		{
			const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);
			const UGA_ShadowGodsBase* Ability = Spec ? Cast<UGA_ShadowGodsBase>(Spec->Ability) : nullptr;
			if (Ability && Ability->AIMinRange <= 0.f)
			{
				MaxRange = FMath::Max(MaxRange, Ability->AIMaxRange);
			}
		}
	}
	return FMath::Max(120.f, MaxRange * 0.85f);
}

bool AShadowGodsAIControllerBase::TryStartAttack(AShadowGodsEnemyCharacterBase* Enemy, AShadowGodsCharacterBase* CurrentTarget, float Distance)
{
	UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();
	if (!ASC)
	{
		return false;
	}

	struct FCandidate
	{
		FGameplayAbilitySpecHandle Handle;
		float Weight;
	};
	TArray<FCandidate> Candidates;
	float TotalWeight = 0.f;
	bool bLineOfSightChecked = false;
	bool bHasLineOfSight = false;

	for (const FGameplayAbilitySpecHandle& Handle : Enemy->GetAttackAbilityHandles())
	{
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);
		const UGA_ShadowGodsBase* Ability = Spec ? Cast<UGA_ShadowGodsBase>(Spec->Ability) : nullptr;
		if (!Ability || Ability->AIMaxRange <= 0.f || Distance < Ability->AIMinRange || Distance > Ability->AIMaxRange)
		{
			continue;
		}
		if (UGA_ShadowGodsBase::GetCooldownRemaining(Enemy, Ability->GetClass()) > 0.f)
		{
			continue;
		}
		// Ranged and lunging attacks need a clear line to the target.
		if (Ability->AIMinRange > 0.f)
		{
			if (!bLineOfSightChecked)
			{
				bHasLineOfSight = HasLineOfSight(CurrentTarget);
				bLineOfSightChecked = true;
			}
			if (!bHasLineOfSight)
			{
				continue;
			}
		}
		Candidates.Add({ Handle, FMath::Max(0.01f, Ability->AIWeight) });
		TotalWeight += FMath::Max(0.01f, Ability->AIWeight);
	}

	if (Candidates.Num() == 0)
	{
		return false;
	}

	AShadowGodsGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShadowGodsGameMode>() : nullptr;
	if (GameMode && !GameMode->RequestAttackToken(CurrentTarget, this))
	{
		return false;
	}

	float Roll = FMath::FRandRange(0.f, TotalWeight);
	FGameplayAbilitySpecHandle Chosen = Candidates.Last().Handle;
	for (const FCandidate& Candidate : Candidates)
	{
		Roll -= Candidate.Weight;
		if (Roll <= 0.f)
		{
			Chosen = Candidate.Handle;
			break;
		}
	}

	return ASC->TryActivateAbility(Chosen);
}

AShadowGodsCharacterBase* AShadowGodsAIControllerBase::FindVisibleTarget(const AShadowGodsEnemyCharacterBase* Enemy) const
{
	const UWorld* World = GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	const float AggroMultiplier = GameState ? GameState->GetDifficultySettings().EnemyAggroRadiusMultiplier : 1.f;
	const float AggroRadius = Enemy->AggroRadius * AggroMultiplier;

	AShadowGodsCharacterBase* Best = nullptr;
	float BestDistance = AggroRadius;
	for (TActorIterator<AShadowGodsCharacterBase> It(GetWorld()); It; ++It)
	{
		AShadowGodsCharacterBase* Candidate = *It;
		if (!Enemy->IsHostileTo(Candidate) || Candidate->HasGameplayTag(ShadowGodsGameplayTags::State_Stealth))
		{
			continue;
		}
		const float Distance = FVector::Dist(Candidate->GetActorLocation(), Enemy->GetActorLocation());
		if (Distance > BestDistance)
		{
			continue;
		}
		// Don't chase players who are beyond the leash - they'd just be dropped again.
		if (FVector::Dist(Candidate->GetActorLocation(), Enemy->GetHomeLocation()) > Enemy->LeashRadius)
		{
			continue;
		}
		if (Distance > ShadowGodsAITuning::ProximityAggroRadius && !HasLineOfSight(Candidate))
		{
			continue;
		}
		Best = Candidate;
		BestDistance = Distance;
	}
	return Best;
}

bool AShadowGodsAIControllerBase::HasLineOfSight(const AActor* Other) const
{
	return Other && LineOfSightTo(Other);
}

void AShadowGodsAIControllerBase::MoveTowards(const FVector& Goal, float AcceptanceRadius)
{
	APawn* ControlledPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!ControlledPawn || !World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (Now >= NextRepathTime)
	{
		NextRepathTime = Now + 0.4;
		const EPathFollowingRequestResult::Type Result = MoveToLocation(Goal, AcceptanceRadius, true, true, false, true, nullptr, true);
		if (Result != EPathFollowingRequestResult::Failed)
		{
			return;
		}
	}
	else if (GetMoveStatus() == EPathFollowingStatus::Moving)
	{
		return;
	}

	// No navmesh (or no path): steer straight at the goal.
	const FVector ToGoal = (Goal - ControlledPawn->GetActorLocation()).GetSafeNormal2D();
	if (FVector::Dist2D(Goal, ControlledPawn->GetActorLocation()) > AcceptanceRadius)
	{
		ControlledPawn->AddMovementInput(ToGoal, 1.f);
	}
}

void AShadowGodsAIControllerBase::Strafe(const AShadowGodsCharacterBase* Around, float DeltaSeconds)
{
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || !Around)
	{
		return;
	}

	if (GetMoveStatus() == EPathFollowingStatus::Moving)
	{
		StopMovement();
	}

	// Occasionally switch direction so the circling doesn't look mechanical.
	if (FMath::FRand() < DeltaSeconds * 0.4f)
	{
		StrafeSign = -StrafeSign;
	}

	const FVector ToTarget = (Around->GetActorLocation() - ControlledPawn->GetActorLocation()).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(ToTarget, FVector::UpVector) * StrafeSign;
	ControlledPawn->AddMovementInput(Side, 0.35f);
}
