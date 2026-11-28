#include "AI/Enemies/ShadowGodsEnemy_BarrowWarden.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Components/CapsuleComponent.h"

AShadowGodsEnemy_BarrowWarden::AShadowGodsEnemy_BarrowWarden()
{
	EnemyDisplayName = FText::FromString(TEXT("Barrow Warden"));
	EnemyID = TEXT("Enemy_Barrow_Warden");
	bIsBoss = true;

	BaseStats.MaxHealth = 600.f;
	BaseStats.MaxPoise = 140.f;
	BaseStats.AttackPower = 14.f;
	BaseStats.Defense = 7.f;
	BaseStats.WalkSpeed = 290.f;

	AttackAbilities.Reset();
	AttackAbilities.Add(UGA_Enemy_WardenCleave::StaticClass());
	AttackAbilities.Add(UGA_Enemy_WardenThrust::StaticClass());
	PostAttackPause = FVector2D(0.4f, 0.9f);
	LeashRadius = 3500.f;
	AggroRadius = 1400.f;
	ExperienceReward = 350;
	CurrencyReward = 120;

	GetCapsuleComponent()->SetRelativeScale3D(FVector(1.3f));
	BodyColor = FLinearColor(0.25f, 0.28f, 0.35f);
	WeaponColor = FLinearColor(0.6f, 0.55f, 0.4f);
}
