#include "AI/Enemies/ShadowGodsEnemy_CultistCaster.h"
#include "Abilities/ShadowGodsNativeAbilities.h"

AShadowGodsEnemy_CultistCaster::AShadowGodsEnemy_CultistCaster()
{
	EnemyDisplayName = FText::FromString(TEXT("Cultist Warlock"));
	EnemyID = TEXT("Enemy_Cultist_Warlock");

	// Fragile at range; forces the player to close the distance or break line of sight.
	BaseStats.MaxHealth = 90.f;
	BaseStats.MaxPoise = 30.f;
	BaseStats.AttackPower = 8.f;
	BaseStats.Defense = 2.f;
	BaseStats.WalkSpeed = 360.f;

	AttackAbilities.Add(UGA_Enemy_ForbiddenBolt::StaticClass());
	AttackAbilities.Add(UGA_Enemy_CultistShove::StaticClass());
	PreferredRange = 900.f;
	AggroRadius = 1500.f;
	PostAttackPause = FVector2D(0.6f, 1.2f);
	ExperienceReward = 45;
	CurrencyReward = 18;

	BodyColor = FLinearColor(0.35f, 0.1f, 0.45f);
	WeaponColor = FLinearColor(0.6f, 0.2f, 0.9f);
}
