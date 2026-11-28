#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "Abilities/ShadowGodsNativeAbilities.h"

AShadowGodsEnemy_Undead::AShadowGodsEnemy_Undead()
{
	EnemyDisplayName = FText::FromString(TEXT("Undead Wight"));
	EnemyID = TEXT("Enemy_Undead_Wight");

	// Slow and high-poise: built to punish button-mashing, not to out-run the player.
	BaseStats.MaxHealth = 140.f;
	BaseStats.MaxPoise = 80.f;
	BaseStats.AttackPower = 10.f;
	BaseStats.Defense = 4.f;
	BaseStats.WalkSpeed = 230.f;

	AttackAbilities.Add(UGA_Enemy_WightSlam::StaticClass());
	PostAttackPause = FVector2D(0.5f, 1.1f);
	ExperienceReward = 35;
	CurrencyReward = 12;

	BodyColor = FLinearColor(0.55f, 0.6f, 0.5f);
	WeaponColor = FLinearColor(0.35f, 0.3f, 0.25f);
}
