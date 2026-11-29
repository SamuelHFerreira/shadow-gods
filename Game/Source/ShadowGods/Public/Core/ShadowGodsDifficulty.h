#pragma once

#include "CoreMinimal.h"
#include "ShadowGodsDifficulty.generated.h"

/**
 * Game-wide difficulty, chosen once per session (URL option "?difficulty=easy", the
 * "-difficulty=easy" command-line switch, or the start menu) and replicated through
 * AShadowGodsGameState. Easy is meant to be finishable by a player with no Souls-like
 * experience: slower telegraphs, longer punish windows, one attacker at a time.
 */
UENUM(BlueprintType)
enum class EShadowGodsDifficulty : uint8
{
	Easy,
	Normal,
	Hard
};

/** Every knob a difficulty level turns. All multipliers are 1.0 on Normal. */
USTRUCT(BlueprintType)
struct SHADOWGODS_API FShadowGodsDifficultySettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float EnemyHealthMultiplier = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float EnemyDamageMultiplier = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float EnemyPoiseDamageMultiplier = 1.f;

	/** Scales enemy attack wind-ups. Above 1 gives the player more time to react to a telegraph. */
	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float EnemyWindupMultiplier = 1.f;

	/** Scales enemy post-attack recovery. Above 1 widens the window to punish. */
	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float EnemyRecoveryMultiplier = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float EnemyAggroRadiusMultiplier = 1.f;

	/** How many enemies may be mid-attack against the same player at once. */
	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	int32 MaxSimultaneousAttackers = 2;

	/** Healing potions refilled for free at a shrine or on respawn. */
	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	int32 FreePotionRefill = 3;

	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float PotionHealFraction = 0.4f;

	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float ExperienceMultiplier = 1.f;

	/** How soon before a hit a raised guard still counts as a perfect block (no damage). */
	UPROPERTY(BlueprintReadOnly, Category = "Difficulty")
	float PerfectBlockWindowSeconds = 0.25f;
};

namespace ShadowGodsDifficulty
{
	SHADOWGODS_API FShadowGodsDifficultySettings GetSettings(EShadowGodsDifficulty Difficulty);

	/** Accepts "easy"/"normal"/"hard" (case-insensitive); anything else returns Fallback. */
	SHADOWGODS_API EShadowGodsDifficulty FromString(const FString& Value, EShadowGodsDifficulty Fallback);

	SHADOWGODS_API FString ToString(EShadowGodsDifficulty Difficulty);
}
