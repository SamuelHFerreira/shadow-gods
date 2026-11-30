#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GA_ShadowGodsBase.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "AI/ShadowGodsAIControllerBase.h"
#include "Core/ShadowGodsGameMode.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsMessages.h"
#include "GameFramework/PlayerState.h"
#include "ShadowGods.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "ShadowGodsGameplayTags.h"

AShadowGodsEnemyCharacterBase::AShadowGodsEnemyCharacterBase()
{
	// Without this, enemies were possessed by the engine's default AAIController, so the
	// behavior tree and sight perception in AShadowGodsAIControllerBase never ran. Per-archetype
	// Blueprints can still override AIControllerClass with a subclass that sets BehaviorTreeAsset.
	AIControllerClass = AShadowGodsAIControllerBase::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	Team = EShadowGodsTeam::Monsters;

	// AI turns towards its focus (the player) rather than its velocity.
	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = true;
		Movement->RotationRate = FRotator(0.f, 360.f, 0.f);
	}
}

void AShadowGodsEnemyCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShadowGodsEnemyCharacterBase, EnemyDisplayName);
	DOREPLIFETIME(AShadowGodsEnemyCharacterBase, EncounterID);
	DOREPLIFETIME(AShadowGodsEnemyCharacterBase, bIsBoss);
	DOREPLIFETIME(AShadowGodsEnemyCharacterBase, YieldHealthFraction);
}

void AShadowGodsEnemyCharacterBase::BeginPlay()
{
	BaseWalkSpeed = BaseStats.WalkSpeed;

	Super::BeginPlay();

	HomeLocation = GetActorLocation();

	if (!HasAuthority() || !AbilitySystemComponent)
	{
		return;
	}

	auto SetBase = [this](const FGameplayAttribute& Attribute, float Value)
	{
		AbilitySystemComponent->SetNumericAttributeBase(Attribute, Value);
	};
	SetBase(UShadowGodsCoreAttributeSet::GetMaxHealthAttribute(), BaseStats.MaxHealth);
	SetBase(UShadowGodsCoreAttributeSet::GetMaxPoiseAttribute(), BaseStats.MaxPoise);
	SetBase(UShadowGodsCoreAttributeSet::GetAttackPowerAttribute(), BaseStats.AttackPower);
	SetBase(UShadowGodsCoreAttributeSet::GetDefenseAttribute(), BaseStats.Defense);
	SetBase(UShadowGodsCoreAttributeSet::GetMaxStaminaAttribute(), 100.f);
	SetBase(UShadowGodsCoreAttributeSet::GetMaxManaAttribute(), 0.f);

	if (DefaultAttributesEffect)
	{
		const FGameplayEffectContextHandle ContextHandle = AbilitySystemComponent->MakeEffectContext();
		AbilitySystemComponent->BP_ApplyGameplayEffectToSelf(DefaultAttributesEffect, 1, ContextHandle);
	}

	for (const TSubclassOf<UGA_ShadowGodsBase>& AbilityClass : AttackAbilities)
	{
		if (AbilityClass)
		{
			AttackAbilityHandles.Add(AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this)));
		}
	}

	const UWorld* World = GetWorld();
	const AShadowGodsGameState* GameState = World ? World->GetGameState<AShadowGodsGameState>() : nullptr;
	ApplyDifficulty(GameState ? GameState->Difficulty : EShadowGodsDifficulty::Normal);
	RestoreVitals();
}

void AShadowGodsEnemyCharacterBase::ApplyDifficulty(EShadowGodsDifficulty Difficulty)
{
	if (!HasAuthority() || !AbilitySystemComponent || !CoreAttributes)
	{
		return;
	}

	const FShadowGodsDifficultySettings Settings = ShadowGodsDifficulty::GetSettings(Difficulty);
	const float HealthFraction = bDifficultyApplied ? GetHealthFraction() : 1.f;

	AbilitySystemComponent->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetMaxHealthAttribute(), BaseStats.MaxHealth * Settings.EnemyHealthMultiplier);
	AbilitySystemComponent->SetNumericAttributeBase(UShadowGodsCoreAttributeSet::GetHealthAttribute(), GetMaxHealth() * HealthFraction);

	OutgoingDamageMultiplier = Settings.EnemyDamageMultiplier;
	OutgoingPoiseDamageMultiplier = Settings.EnemyPoiseDamageMultiplier;
	AttackWindupScale = Settings.EnemyWindupMultiplier;
	AttackRecoveryScale = Settings.EnemyRecoveryMultiplier;
	bDifficultyApplied = true;
}

void AShadowGodsEnemyCharacterBase::ResetEncounterState()
{
	if (!HasAuthority() || IsDead() || IsYielded())
	{
		return;
	}

	if (AShadowGodsAIControllerBase* AIController = Cast<AShadowGodsAIControllerBase>(GetController()))
	{
		AIController->ResetAggro();
	}
	RestoreVitals();
}

void AShadowGodsEnemyCharacterBase::HandleDeath(AActor* Killer)
{
	Super::HandleDeath(Killer);

	if (!HasAuthority())
	{
		return;
	}

	// Corpses neither block nor get hit; they lie down (see TickVisuals) and fade after a while.
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (AShadowGodsAIControllerBase* AIController = Cast<AShadowGodsAIControllerBase>(GetController()))
	{
		AIController->ResetAggro();
		AIController->StopMovement();
	}

	if (UWorld* World = GetWorld())
	{
		if (AShadowGodsGameMode* GameMode = World->GetAuthGameMode<AShadowGodsGameMode>())
		{
			GameMode->HandleEnemyKilled(this, Killer);
		}
		SetLifeSpan(15.f);
	}
}

namespace ShadowGodsEnemyYield
{
	/** Players within this distance hear the yield line (the shared experience radius). */
	static constexpr float LineRadius = 4000.f;
}

bool AShadowGodsEnemyCharacterBase::IsYielded() const
{
	return HasGameplayTag(ShadowGodsGameplayTags::State_Yielded);
}

void AShadowGodsEnemyCharacterBase::HandleYield(AActor* Victor)
{
	if (!HasAuthority() || !AbilitySystemComponent || IsDead() || IsYielded())
	{
		return;
	}

	// The tag replicates (Team does not), so clients and the autoplay bot see the enemy stand down;
	// AShadowGodsCharacterBase::IsHostileTo checks both.
	AbilitySystemComponent->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Yielded, 1, EGameplayTagReplicationState::TagOnly);
	Team = EShadowGodsTeam::Neutral;
	AbilitySystemComponent->CancelAllAbilities();
	TelegraphReach = 0.f;
	TelegraphTarget = nullptr;

	if (AShadowGodsAIControllerBase* AIController = Cast<AShadowGodsAIControllerBase>(GetController()))
	{
		// Home, keeping its wounds: a yield is not a reset.
		AIController->StopMovement();
		AIController->ResetAggro(false);
	}

	const FString Line = YieldLine.ToString();
	UE_LOG(LogShadowGods, Display, TEXT("%s yields at %.0f%% health."), *EnemyDisplayName.ToString(), GetHealthFraction() * 100.f);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const AGameStateBase* GameState = World->GetGameState();
	if (GameState && !Line.IsEmpty())
	{
		for (const APlayerState* Listener : GameState->PlayerArray)
		{
			const APawn* Pawn = Listener ? Listener->GetPawn() : nullptr;
			if (Pawn && FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) <= ShadowGodsEnemyYield::LineRadius)
			{
				ShadowGodsMessages::Send(Listener, EShadowGodsMessageKind::Dialogue, EnemyDisplayName.ToString(), Line);
			}
		}
	}
	if (AShadowGodsGameMode* GameMode = World->GetAuthGameMode<AShadowGodsGameMode>())
	{
		GameMode->HandleEnemyKilled(this, Victor);
	}
}
