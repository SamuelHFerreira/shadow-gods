#pragma once

#include "CoreMinimal.h"
#include "Characters/ShadowGodsCharacterBase.h"
#include "GameplayTagContainer.h"
#include "GameplayAbilitySpecHandle.h"
#include "Core/ShadowGodsDifficulty.h"
#include "ShadowGodsEnemyCharacterBase.generated.h"

class UGameplayEffect;
class UGA_ShadowGodsBase;

/** Base attributes for an enemy archetype on Normal difficulty. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsEnemyStats
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float MaxPoise = 50.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float AttackPower = 8.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float Defense = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float WalkSpeed = 350.f;
};

/**
 * Base for every enemy archetype. BaseStats and AttackAbilities define the archetype natively;
 * DefaultAttributesEffect (optional) is still applied on top for data-authored overrides. Stats
 * are scaled by the session difficulty (see ApplyDifficulty), so the same placement plays on
 * Easy, Normal and Hard.
 */
UCLASS(Abstract)
class SHADOWGODS_API AShadowGodsEnemyCharacterBase : public AShadowGodsCharacterBase
{
	GENERATED_BODY()

public:
	AShadowGodsEnemyCharacterBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditDefaultsOnly, Replicated, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	FText EnemyDisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	TSubclassOf<UGameplayEffect> DefaultAttributesEffect;

	virtual FName GetArtArchetype() const override { return ArtArchetypeOverride.IsNone() ? EnemyID : ArtArchetypeOverride; }

	/** Canonical bestiary ID (GDD/data-dictionary.md), matched by KillEnemyType quest objectives. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	FName EnemyID;

	/** Which encounter this enemy belongs to, matched by KillEncounter quest objectives. Replicated so clients' HUD/autoplay can tell which enemies a quest wants. */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	FName EncounterID;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	FShadowGodsEnemyStats BaseStats;

	/** Granted at spawn; the AI picks among them by range (UGA_ShadowGodsBase::AIMinRange/AIMaxRange). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	TArray<TSubclassOf<UGA_ShadowGodsBase>> AttackAbilities;

	/** Distance at which the enemy notices a player in line of sight (before difficulty scaling). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|AI")
	float AggroRadius = 1100.f;

	/** The enemy gives up and walks home once this far from its spawn point. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ShadowGods|AI")
	float LeashRadius = 2600.f;

	/** Casters try to keep this distance from their target (0 = melee: close in). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|AI")
	float PreferredRange = 0.f;

	/** Random pause after each attack before the next decision (seconds, before difficulty scaling). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|AI")
	FVector2D PostAttackPause = FVector2D(0.3f, 0.8f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	int32 ExperienceReward = 30;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	int32 CurrencyReward = 10;

	/** Bosses get a large health bar on the HUD. */
	UPROPERTY(EditDefaultsOnly, Replicated, BlueprintReadOnly, Category = "ShadowGods|Enemy")
	bool bIsBoss = false;

	const FVector& GetHomeLocation() const { return HomeLocation; }
	const TArray<FGameplayAbilitySpecHandle>& GetAttackAbilityHandles() const { return AttackAbilityHandles; }

	/** Server-only. Re-applies difficulty multipliers (health is scaled proportionally). */
	void ApplyDifficulty(EShadowGodsDifficulty Difficulty);

	/** Server-only. Souls-like reset: full health, aggro dropped, walk home. */
	virtual void ResetEncounterState();

	virtual void HandleDeath(AActor* Killer) override;

protected:
	virtual void BeginPlay() override;

private:
	FVector HomeLocation = FVector::ZeroVector;
	TArray<FGameplayAbilitySpecHandle> AttackAbilityHandles;
	bool bDifficultyApplied = false;
};
