#include "AI/Enemies/ShadowGodsEnemy_Galeport.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Components/CapsuleComponent.h"

AShadowGodsEnemy_SkyPirate::AShadowGodsEnemy_SkyPirate()
{
	EnemyDisplayName = FText::FromString(TEXT("Sky Pirate"));
	EnemyID = TEXT("Enemy_SkyPirate");
	BaseStats.MaxHealth = 120.f;
	BaseStats.MaxPoise = 55.f;
	BaseStats.AttackPower = 9.f;
	BaseStats.Defense = 3.f;
	BaseStats.WalkSpeed = 330.f;
	AttackAbilities.Add(UGA_Enemy_PirateCutlass::StaticClass());
	PostAttackPause = FVector2D(0.5f, 1.f);
	ExperienceReward = 40;
	CurrencyReward = 15;
	BodyColor = FLinearColor(0.5f, 0.2f, 0.12f);
	WeaponColor = FLinearColor(0.6f, 0.6f, 0.6f);
}

AShadowGodsEnemy_PirateGunner::AShadowGodsEnemy_PirateGunner()
{
	EnemyDisplayName = FText::FromString(TEXT("Pirate Gunner"));
	EnemyID = TEXT("Enemy_PirateGunner");
	BaseStats.MaxHealth = 90.f;
	BaseStats.MaxPoise = 35.f;
	BaseStats.AttackPower = 8.f;
	BaseStats.Defense = 2.f;
	BaseStats.WalkSpeed = 320.f;
	AttackAbilities.Add(UGA_Enemy_PirateFlintlock::StaticClass());
	AttackAbilities.Add(UGA_Enemy_CultistShove::StaticClass());
	PreferredRange = 900.f;
	AggroRadius = 1500.f;
	PostAttackPause = FVector2D(0.6f, 1.2f);
	ExperienceReward = 40;
	CurrencyReward = 18;
	BodyColor = FLinearColor(0.35f, 0.15f, 0.1f);
	WeaponColor = FLinearColor(0.5f, 0.4f, 0.25f);
}

AShadowGodsEnemy_Smuggler::AShadowGodsEnemy_Smuggler()
{
	EnemyDisplayName = FText::FromString(TEXT("Smuggler"));
	EnemyID = TEXT("Enemy_Smuggler");
	BaseStats.MaxHealth = 95.f;
	BaseStats.MaxPoise = 40.f;
	BaseStats.AttackPower = 8.f;
	BaseStats.Defense = 2.f;
	BaseStats.WalkSpeed = 380.f;
	AttackAbilities.Add(UGA_Enemy_SmugglerStab::StaticClass());
	PostAttackPause = FVector2D(0.45f, 0.9f);
	ExperienceReward = 35;
	CurrencyReward = 20;
	BodyColor = FLinearColor(0.25f, 0.22f, 0.18f);
	WeaponColor = FLinearColor(0.6f, 0.6f, 0.6f);
}

AShadowGodsEnemy_AetherWraith::AShadowGodsEnemy_AetherWraith()
{
	EnemyDisplayName = FText::FromString(TEXT("Aether Wraith"));
	EnemyID = TEXT("Enemy_AetherWraith");
	BaseStats.MaxHealth = 110.f;
	BaseStats.MaxPoise = 45.f;
	BaseStats.AttackPower = 9.f;
	BaseStats.Defense = 2.f;
	BaseStats.WalkSpeed = 260.f;
	AttackAbilities.Add(UGA_Enemy_AetherLance::StaticClass());
	AttackAbilities.Add(UGA_Enemy_AetherTouch::StaticClass());
	PreferredRange = 1000.f;
	AggroRadius = 1500.f;
	PostAttackPause = FVector2D(0.6f, 1.3f);
	ExperienceReward = 45;
	CurrencyReward = 10;
	BodyColor = FLinearColor(0.3f, 0.75f, 0.75f);
	WeaponColor = FLinearColor(0.4f, 1.f, 0.9f);
}

AShadowGodsEnemy_Duelist::AShadowGodsEnemy_Duelist()
{
	EnemyDisplayName = FText::FromString(TEXT("Iron Mags"));
	EnemyID = TEXT("Enemy_Duelist");
	BaseStats.MaxHealth = 230.f;
	BaseStats.MaxPoise = 70.f;
	BaseStats.AttackPower = 11.f;
	BaseStats.Defense = 4.f;
	BaseStats.WalkSpeed = 360.f;
	AttackAbilities.Add(UGA_Enemy_DuelistRiposte::StaticClass());
	AttackAbilities.Add(UGA_Enemy_DuelistLunge::StaticClass());
	PostAttackPause = FVector2D(0.5f, 1.f);
	// She waits in the Gilded Gull's yard for a challenger rather than roaming the street.
	AggroRadius = 650.f;
	LeashRadius = 900.f;
	ExperienceReward = 120;
	CurrencyReward = 40;
	BodyColor = FLinearColor(0.55f, 0.5f, 0.45f);
	WeaponColor = FLinearColor(0.8f, 0.8f, 0.8f);
}

AShadowGodsEnemy_PirateLord::AShadowGodsEnemy_PirateLord()
{
	EnemyDisplayName = FText::FromString(TEXT("Captain Sorrel Vex"));
	EnemyID = TEXT("Enemy_PirateLord");
	bIsBoss = true;
	BaseStats.MaxHealth = 440.f;
	BaseStats.MaxPoise = 120.f;
	BaseStats.AttackPower = 13.f;
	BaseStats.Defense = 6.f;
	BaseStats.WalkSpeed = 320.f;
	AttackAbilities.Reset();
	AttackAbilities.Add(UGA_Enemy_PirateLordSweep::StaticClass());
	AttackAbilities.Add(UGA_Enemy_PirateCutlass::StaticClass());
	AttackAbilities.Add(UGA_Enemy_PirateLordBlunderbuss::StaticClass());
	PostAttackPause = FVector2D(0.45f, 0.95f);
	LeashRadius = 2600.f;
	AggroRadius = 1400.f;
	ExperienceReward = 300;
	CurrencyReward = 120;
	GetCapsuleComponent()->SetRelativeScale3D(FVector(1.12f));
	BodyColor = FLinearColor(0.15f, 0.12f, 0.2f);
	WeaponColor = FLinearColor(0.85f, 0.7f, 0.35f);
}
