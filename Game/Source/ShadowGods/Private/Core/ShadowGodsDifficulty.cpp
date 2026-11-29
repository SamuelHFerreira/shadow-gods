#include "Core/ShadowGodsDifficulty.h"

namespace ShadowGodsDifficulty
{
	FShadowGodsDifficultySettings GetSettings(EShadowGodsDifficulty Difficulty)
	{
		FShadowGodsDifficultySettings Settings;

		switch (Difficulty)
		{
		case EShadowGodsDifficulty::Easy:
			Settings.EnemyHealthMultiplier = 0.7f;
			Settings.EnemyDamageMultiplier = 0.5f;
			Settings.EnemyPoiseDamageMultiplier = 0.6f;
			Settings.EnemyWindupMultiplier = 1.4f;
			Settings.EnemyRecoveryMultiplier = 1.4f;
			Settings.EnemyAggroRadiusMultiplier = 0.8f;
			Settings.MaxSimultaneousAttackers = 1;
			Settings.FreePotionRefill = 5;
			Settings.PotionHealFraction = 0.5f;
			Settings.ExperienceMultiplier = 1.5f;
			Settings.PerfectBlockWindowSeconds = 0.35f;
			break;

		case EShadowGodsDifficulty::Hard:
			Settings.EnemyHealthMultiplier = 1.25f;
			Settings.EnemyDamageMultiplier = 1.25f;
			Settings.EnemyPoiseDamageMultiplier = 1.2f;
			Settings.EnemyWindupMultiplier = 0.9f;
			Settings.EnemyRecoveryMultiplier = 0.9f;
			Settings.EnemyAggroRadiusMultiplier = 1.2f;
			Settings.MaxSimultaneousAttackers = 3;
			Settings.FreePotionRefill = 3;
			Settings.PotionHealFraction = 0.35f;
			Settings.ExperienceMultiplier = 1.f;
			Settings.PerfectBlockWindowSeconds = 0.2f;
			break;

		case EShadowGodsDifficulty::Normal:
		default:
			break;
		}

		return Settings;
	}

	EShadowGodsDifficulty FromString(const FString& Value, EShadowGodsDifficulty Fallback)
	{
		if (Value.Equals(TEXT("easy"), ESearchCase::IgnoreCase))
		{
			return EShadowGodsDifficulty::Easy;
		}
		if (Value.Equals(TEXT("normal"), ESearchCase::IgnoreCase))
		{
			return EShadowGodsDifficulty::Normal;
		}
		if (Value.Equals(TEXT("hard"), ESearchCase::IgnoreCase))
		{
			return EShadowGodsDifficulty::Hard;
		}
		return Fallback;
	}

	FString ToString(EShadowGodsDifficulty Difficulty)
	{
		switch (Difficulty)
		{
		case EShadowGodsDifficulty::Easy: return TEXT("Easy");
		case EShadowGodsDifficulty::Hard: return TEXT("Hard");
		case EShadowGodsDifficulty::Normal:
		default: return TEXT("Normal");
		}
	}
}
