#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Abilities/ExecCalc_Damage.h"
#include "Abilities/GA_Sprint.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "AI/Enemies/ShadowGodsEnemy_Beastkin.h"
#include "AI/Enemies/ShadowGodsEnemy_CultistCaster.h"
#include "AI/Enemies/ShadowGodsEnemy_BarrowWarden.h"
#include "AI/Enemies/ShadowGodsEnemy_Galeport.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Characters/ShadowGodsInteractable.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Items/ShadowGodsVessels.h"
#include "Art/ShadowGodsAirshipComponent.h"
#include "Art/ShadowGodsMeshBuilder.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "StaticMeshResources.h"
#include "Net/ShadowGodsNPCActor.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Quests/ShadowGodsQuestSubsystem.h"
#include "World/ShadowGodsSliceWorldSubsystem.h"
#include "World/ShadowGodsSliceLayout.h"
#include "World/ShadowGodsGaleportLayout.h"
#include "World/ShadowGodsSliceArt.h"
#include "World/ShadowGodsVoyageSubsystem.h"
#include "AbilitySystemComponent.h"
#include "Algo/Reverse.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsGameplayTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Applies one hit from Source to Target exactly as an attack ability would. */
	void Hit(AShadowGodsCharacterBase* Source, AShadowGodsCharacterBase* Target, float BaseDamage, float BasePoise, float Multiplier = 1.f)
	{
		UAbilitySystemComponent* SourceASC = Source->GetAbilitySystemComponent();
		FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
		Context.AddSourceObject(Source);
		FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(UGE_ShadowGodsDamage::StaticClass(), 1, Context);
		Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Base, BaseDamage);
		Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_PoiseBase, BasePoise);
		Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Multiplier, Multiplier);
		SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Target->GetAbilitySystemComponent());
	}

	void SetAttribute(AShadowGodsCharacterBase* Character, const FGameplayAttribute& Attribute, float Value)
	{
		Character->GetAbilitySystemComponent()->SetNumericAttributeBase(Attribute, Value);
	}

	/** A player character (Defense 5, 100 HP defaults) facing +X, with an Undead Wight in front of it. */
	struct FDuel
	{
		FShadowGodsTestWorld TestWorld;
		AShadowGodsPlayerCharacter* Player = nullptr;
		AShadowGodsEnemy_Undead* Wight = nullptr;

		FDuel()
		{
			Player = TestWorld.Spawn<AShadowGodsPlayerCharacter>(FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator);
			Wight = TestWorld.Spawn<AShadowGodsEnemy_Undead>(FVector(200.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f));
			Player->SetActorRotation(FRotator::ZeroRotator);
			SetAttribute(Player, UShadowGodsCoreAttributeSet::GetMaxHealthAttribute(), 100.f);
			SetAttribute(Player, UShadowGodsCoreAttributeSet::GetHealthAttribute(), 100.f);
			SetAttribute(Player, UShadowGodsCoreAttributeSet::GetDefenseAttribute(), 5.f);
			SetAttribute(Player, UShadowGodsCoreAttributeSet::GetMaxStaminaAttribute(), 100.f);
			SetAttribute(Player, UShadowGodsCoreAttributeSet::GetStaminaAttribute(), 100.f);
			SetAttribute(Player, UShadowGodsCoreAttributeSet::GetMaxPoiseAttribute(), 50.f);
			SetAttribute(Player, UShadowGodsCoreAttributeSet::GetPoiseAttribute(), 50.f);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsDamageFormulaTest, "ShadowGods.Combat.DamageFormula", ShadowGodsGameplayTests::Flags)
bool FShadowGodsDamageFormulaTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	FDuel Duel;
	TestNotNull(TEXT("Player spawned"), Duel.Player);
	TestNotNull(TEXT("Wight spawned"), Duel.Wight);
	if (!Duel.Player || !Duel.Wight)
	{
		return false;
	}

	// Wight AttackPower 10 (Normal difficulty in a world without a game mode).
	TestEqual(TEXT("Wight attack power"), Duel.Wight->GetAbilitySystemComponent()->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetAttackPowerAttribute()), 10.f);

	// (18 base + 10 AP) - 5 defense = 23.
	Hit(Duel.Wight, Duel.Player, 18.f, 0.f);
	TestEqual(TEXT("(Base + AttackPower) - Defense"), Duel.Player->GetHealth(), 77.f, 0.01f);

	// Difficulty multiplier scales the final number: 23 * 0.5.
	Hit(Duel.Wight, Duel.Player, 18.f, 0.f, 0.5f);
	TestEqual(TEXT("Damage multiplier applies to the mitigated damage"), Duel.Player->GetHealth(), 77.f - 11.5f, 0.01f);

	// Huge defense still lets 20% through.
	SetAttribute(Duel.Player, UShadowGodsCoreAttributeSet::GetDefenseAttribute(), 1000.f);
	const float Before = Duel.Player->GetHealth();
	Hit(Duel.Wight, Duel.Player, 18.f, 0.f);
	TestEqual(TEXT("Damage floor is 20% of raw damage"), Before - Duel.Player->GetHealth(), 28.f * 0.2f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsBlockingTest, "ShadowGods.Combat.BlockingAndGuardBreak", ShadowGodsGameplayTests::Flags)
bool FShadowGodsBlockingTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	FDuel Duel;
	UAbilitySystemComponent* PlayerASC = Duel.Player->GetAbilitySystemComponent();
	PlayerASC->AddLooseGameplayTag(ShadowGodsGameplayTags::State_Blocking);

	// No off-hand: a weapon guard. A blocked frontal hit lets its damage fraction of the 23
	// health and its poise fraction through, and costs stamina per point of (unblocked) damage.
	TestEqual(TEXT("Bare player guards with the weapon"), Duel.Player->GetGuardTier(), EShadowGodsGuardTier::Weapon);
	const FShadowGodsGuardValues Guard = UExecCalc_Damage::GetGuardValues(EShadowGodsGuardTier::Weapon);
	Hit(Duel.Wight, Duel.Player, 18.f, 40.f);
	TestEqual(TEXT("Blocked hit lets the guard's damage fraction through"), Duel.Player->GetHealth(), 100.f - 23.f * Guard.DamageFraction, 0.01f);
	TestEqual(TEXT("Blocked hit costs stamina"), Duel.Player->GetStamina(), 100.f - 23.f * Guard.StaminaPerDamage, 0.01f);
	TestEqual(TEXT("Blocked hit lets the guard's poise fraction through"), Duel.Player->GetPoise(), 50.f - 40.f * Guard.PoiseFraction, 0.01f);

	// Not enough stamina: guard break, full damage, double poise damage (which staggers here).
	SetAttribute(Duel.Player, UShadowGodsCoreAttributeSet::GetStaminaAttribute(), 5.f);
	SetAttribute(Duel.Player, UShadowGodsCoreAttributeSet::GetPoiseAttribute(), 50.f);
	const float Before = Duel.Player->GetHealth();
	Hit(Duel.Wight, Duel.Player, 18.f, 40.f);
	TestEqual(TEXT("Guard break takes full damage"), Before - Duel.Player->GetHealth(), 23.f, 0.01f);
	TestEqual(TEXT("Guard break empties stamina"), Duel.Player->GetStamina(), 0.f, 0.01f);
	TestTrue(TEXT("Guard break staggers"), Duel.Player->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered));

	// Hits from behind ignore the block.
	PlayerASC->SetLooseGameplayTagCount(ShadowGodsGameplayTags::State_Staggered, 0);
	SetAttribute(Duel.Player, UShadowGodsCoreAttributeSet::GetStaminaAttribute(), 100.f);
	Duel.Player->SetActorRotation(FRotator(0.f, 180.f, 0.f));
	const float BeforeBack = Duel.Player->GetHealth();
	Hit(Duel.Wight, Duel.Player, 18.f, 0.f);
	TestEqual(TEXT("A hit from behind is not blocked"), BeforeBack - Duel.Player->GetHealth(), 23.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsPerfectBlockTest, "ShadowGods.Combat.PerfectBlock", ShadowGodsGameplayTests::Flags)
bool FShadowGodsPerfectBlockTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	FDuel Duel;
	UAbilitySystemComponent* PlayerASC = Duel.Player->GetAbilitySystemComponent();
	const FShadowGodsGuardValues Guard = UExecCalc_Damage::GetGuardValues(EShadowGodsGuardTier::Weapon);

	// A guard raised fresh (it has been down for a while) is in its perfect-block window.
	Duel.Player->NotifyGuardRaised();
	PlayerASC->AddLooseGameplayTag(ShadowGodsGameplayTags::State_Blocking);
	TestTrue(TEXT("Fresh guard: perfect-block window open"), Duel.Player->IsInPerfectBlockWindow());
	Hit(Duel.Wight, Duel.Player, 18.f, 40.f);
	TestEqual(TEXT("Perfect block: no health lost"), Duel.Player->GetHealth(), 100.f, 0.01f);
	TestEqual(TEXT("Perfect block: no poise lost"), Duel.Player->GetPoise(), 50.f, 0.01f);
	TestEqual(TEXT("Perfect block: a quarter of the stamina"), Duel.Player->GetStamina(), 100.f - 23.f * Guard.StaminaPerDamage * UExecCalc_Damage::PerfectBlockStaminaFraction, 0.01f);

	// Lowering and at once re-raising the guard (block spam) gets no window.
	Duel.Player->NotifyGuardLowered();
	Duel.Player->NotifyGuardRaised();
	TestFalse(TEXT("Re-raised at once: no perfect-block window"), Duel.Player->IsInPerfectBlockWindow());
	Hit(Duel.Wight, Duel.Player, 18.f, 0.f);
	TestEqual(TEXT("Re-raised guard blocks normally"), Duel.Player->GetHealth(), 100.f - 23.f * Guard.DamageFraction, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsGuardTiersTest, "ShadowGods.Combat.EveryClassBlocksShieldBest", ShadowGodsGameplayTests::Flags)
bool FShadowGodsGuardTiersTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	struct FCase { const TCHAR* ClassID; EShadowGodsGuardTier Tier; };
	const FCase Cases[] = {
		{ TEXT("Class_Warrior"), EShadowGodsGuardTier::Shield },
		{ TEXT("Class_Cleric"), EShadowGodsGuardTier::Buckler },
		{ TEXT("Class_Sorcerer"), EShadowGodsGuardTier::Weapon },
		{ TEXT("Class_Rogue"), EShadowGodsGuardTier::Weapon },
		{ TEXT("Class_Sailor"), EShadowGodsGuardTier::Weapon },
	};

	float PreviousFraction = 0.f;
	for (const FCase& Case : Cases)
	{
		FShadowGodsTestWorld TestWorld;
		UShadowGodsProgressionSubsystem* Progression = TestWorld.GameInstance->GetSubsystem<UShadowGodsProgressionSubsystem>();
		AShadowGodsPlayerCharacter* Pawn = TestWorld.Spawn<AShadowGodsPlayerCharacter>(FVector(0.f, 0.f, 100.f));
		AShadowGodsPlayerState* PlayerState = TestWorld.Spawn<AShadowGodsPlayerState>();
		AShadowGodsEnemy_Undead* Wight = TestWorld.Spawn<AShadowGodsEnemy_Undead>(FVector(200.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f));
		if (!Progression || !Pawn || !PlayerState || !Wight)
		{
			AddError(TEXT("Test world setup failed"));
			return false;
		}
		Pawn->SetPlayerState(PlayerState);
		Progression->InitializeCharacter(PlayerState, Pawn, TEXT("Race_Human"), Case.ClassID);
		Pawn->SetActorRotation(FRotator::ZeroRotator);

		TestTrue(FString::Printf(TEXT("%s can block"), Case.ClassID), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Block));
		TestTrue(FString::Printf(TEXT("%s can sprint"), Case.ClassID), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Sprint));
		TestEqual(FString::Printf(TEXT("%s guard tier"), Case.ClassID), Pawn->GetGuardTier(), Case.Tier);

		// The same hit unblocked, then blocked: the fraction that gets through is the tier's.
		const float Full = Pawn->GetHealth();
		Hit(Wight, Pawn, 18.f, 0.f);
		const float Unblocked = Full - Pawn->GetHealth();
		Pawn->RestoreVitals();
		Pawn->GetAbilitySystemComponent()->AddLooseGameplayTag(ShadowGodsGameplayTags::State_Blocking);
		Hit(Wight, Pawn, 18.f, 0.f);
		const float Blocked = Full - Pawn->GetHealth();
		const float Fraction = Unblocked > 0.f ? Blocked / Unblocked : 1.f;
		TestEqual(FString::Printf(TEXT("%s blocked fraction"), Case.ClassID), Fraction, UExecCalc_Damage::GetGuardValues(Case.Tier).DamageFraction, 0.01f);
		TestTrue(FString::Printf(TEXT("%s blocks no better than the class before it"), Case.ClassID), Fraction >= PreviousFraction);
		PreviousFraction = Fraction;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsSprintTest, "ShadowGods.Combat.SprintCostsStamina", ShadowGodsGameplayTests::Flags)
bool FShadowGodsSprintTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	FDuel Duel;
	AShadowGodsPlayerCharacter* Player = Duel.Player;
	UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
	UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
	ASC->GiveAbility(FGameplayAbilitySpec(UGA_Sprint::StaticClass(), 1, static_cast<int32>(EShadowGodsAbilityInputID::Sprint), Player));
	ASC->GiveAbility(FGameplayAbilitySpec(UGA_GuardStance::StaticClass(), 1, static_cast<int32>(EShadowGodsAbilityInputID::Block), Player));

	Player->Tick(0.f);
	const float WalkSpeed = Movement->MaxWalkSpeed;
	TestTrue(TEXT("Sprint starts"), ASC->TryActivateAbilityByClass(UGA_Sprint::StaticClass()));
	TestTrue(TEXT("Sprinting"), Player->IsSprinting());
	Player->Tick(0.f);
	TestEqual(TEXT("Sprint is faster"), Movement->MaxWalkSpeed, WalkSpeed * 1.6f, 0.5f);

	// Standing still costs nothing; running drains 16 stamina a second.
	Player->Tick(1.f);
	TestEqual(TEXT("No drain standing still"), Player->GetStamina(), 100.f, 0.01f);
	Movement->Velocity = FVector(700.f, 0.f, 0.f);
	Player->Tick(1.f);
	TestEqual(TEXT("Running drains stamina"), Player->GetStamina(), 84.f, 0.5f);

	// An empty bar ends the sprint, and an exhausted character can't start one.
	SetAttribute(Player, UShadowGodsCoreAttributeSet::GetStaminaAttribute(), 5.f);
	Player->Tick(1.f);
	TestFalse(TEXT("Out of stamina: sprint ends"), Player->IsSprinting());
	TestFalse(TEXT("Too little stamina to start"), ASC->TryActivateAbilityByClass(UGA_Sprint::StaticClass()));

	// Any other action ends a sprint.
	SetAttribute(Player, UShadowGodsCoreAttributeSet::GetStaminaAttribute(), 100.f);
	TestTrue(TEXT("Sprint restarts"), ASC->TryActivateAbilityByClass(UGA_Sprint::StaticClass()));
	TestTrue(TEXT("Guard goes up"), ASC->TryActivateAbilityByClass(UGA_GuardStance::StaticClass()));
	TestFalse(TEXT("Raising the guard ends the sprint"), Player->IsSprinting());
	TestTrue(TEXT("Guarding"), Player->HasGameplayTag(ShadowGodsGameplayTags::State_Blocking));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsInvulnerabilityTest, "ShadowGods.Combat.InvulnerabilityNegatesHits", ShadowGodsGameplayTests::Flags)
bool FShadowGodsInvulnerabilityTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	FDuel Duel;
	Duel.Player->GetAbilitySystemComponent()->AddLooseGameplayTag(ShadowGodsGameplayTags::State_Invulnerable);
	Hit(Duel.Wight, Duel.Player, 50.f, 100.f);
	TestEqual(TEXT("No health lost during i-frames"), Duel.Player->GetHealth(), 100.f, 0.01f);
	TestEqual(TEXT("No poise lost during i-frames"), Duel.Player->GetPoise(), 50.f, 0.01f);
	TestFalse(TEXT("No stagger during i-frames"), Duel.Player->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsStaggerAndDeathTest, "ShadowGods.Combat.StaggerAndDeath", ShadowGodsGameplayTests::Flags)
bool FShadowGodsStaggerAndDeathTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	FDuel Duel;

	Hit(Duel.Wight, Duel.Player, 0.f, 30.f);
	TestFalse(TEXT("Poise above zero: no stagger"), Duel.Player->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered));
	Hit(Duel.Wight, Duel.Player, 0.f, 30.f);
	TestTrue(TEXT("Poise broken: staggered"), Duel.Player->HasGameplayTag(ShadowGodsGameplayTags::State_Staggered));
	TestEqual(TEXT("Poise refills on stagger"), Duel.Player->GetPoise(), 50.f, 0.01f);

	Hit(Duel.Wight, Duel.Player, 500.f, 0.f);
	TestTrue(TEXT("Zero health: dead"), Duel.Player->IsDead());
	TestEqual(TEXT("Health clamps at zero"), Duel.Player->GetHealth(), 0.f, 0.01f);

	Duel.Player->Revive();
	TestFalse(TEXT("Revive clears death"), Duel.Player->IsDead());
	TestEqual(TEXT("Revive restores health"), Duel.Player->GetHealth(), Duel.Player->GetMaxHealth(), 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsHostilityTest, "ShadowGods.Combat.TeamsAndHostility", ShadowGodsGameplayTests::Flags)
bool FShadowGodsHostilityTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGameplayTests;
	FDuel Duel;
	AShadowGodsEnemy_CultistCaster* Cultist = Duel.TestWorld.Spawn<AShadowGodsEnemy_CultistCaster>(FVector(0.f, 400.f, 100.f));
	TestTrue(TEXT("Players and monsters are hostile"), Duel.Player->IsHostileTo(Duel.Wight));
	TestTrue(TEXT("Monsters and players are hostile"), Duel.Wight->IsHostileTo(Duel.Player));
	TestFalse(TEXT("Monsters don't fight each other"), Duel.Wight->IsHostileTo(Cultist));
	Hit(Duel.Wight, Duel.Player, 500.f, 0.f);
	TestFalse(TEXT("The dead are not hostile"), Duel.Wight->IsHostileTo(Duel.Player));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsEnemyArchetypesTest, "ShadowGods.Enemies.ArchetypesHaveStatsAndAttacks", ShadowGodsGameplayTests::Flags)
bool FShadowGodsEnemyArchetypesTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld;
	const TArray<AShadowGodsEnemyCharacterBase*> Enemies = {
		TestWorld.Spawn<AShadowGodsEnemy_Undead>(FVector(0.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_Beastkin>(FVector(500.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_CultistCaster>(FVector(1000.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_BarrowWarden>(FVector(1500.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_SkyPirate>(FVector(2000.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_PirateGunner>(FVector(2500.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_Smuggler>(FVector(3000.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_AetherWraith>(FVector(3500.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_Duelist>(FVector(4000.f, 0.f, 100.f)),
		TestWorld.Spawn<AShadowGodsEnemy_PirateLord>(FVector(4500.f, 0.f, 100.f)),
	};
	for (AShadowGodsEnemyCharacterBase* Enemy : Enemies)
	{
		if (!TestNotNull(TEXT("Enemy spawned"), Enemy))
		{
			continue;
		}
		const FString Name = Enemy->GetClass()->GetName();
		TestFalse(FString::Printf(TEXT("%s has an EnemyID"), *Name), Enemy->EnemyID.IsNone());
		TestEqual(FString::Printf(TEXT("%s starts at full health"), *Name), Enemy->GetHealth(), Enemy->BaseStats.MaxHealth, 0.01f);
		TestTrue(FString::Printf(TEXT("%s has attacks"), *Name), Enemy->GetAttackAbilityHandles().Num() > 0);
		TestNotNull(FString::Printf(TEXT("%s is AI controlled"), *Name), Enemy->GetController());

		// Every attack must be reachable by the AI: at least one with a positive AI range.
		bool bAnyUsable = false;
		for (const TSubclassOf<UGA_ShadowGodsBase>& AbilityClass : Enemy->AttackAbilities)
		{
			bAnyUsable |= AbilityClass && AbilityClass->GetDefaultObject<UGA_ShadowGodsBase>()->AIMaxRange > 0.f;
		}
		TestTrue(FString::Printf(TEXT("%s has an AI-usable attack"), *Name), bAnyUsable);

		Enemy->ApplyDifficulty(EShadowGodsDifficulty::Easy);
		TestEqual(FString::Printf(TEXT("%s health scales on Easy"), *Name), Enemy->GetMaxHealth(), Enemy->BaseStats.MaxHealth * ShadowGodsDifficulty::GetSettings(EShadowGodsDifficulty::Easy).EnemyHealthMultiplier, 0.01f);
		TestTrue(FString::Printf(TEXT("%s telegraphs slower on Easy"), *Name), Enemy->AttackWindupScale > 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsCharacterCreationTest, "ShadowGods.Progression.CharacterCreationAndTalents", ShadowGodsGameplayTests::Flags)
bool FShadowGodsCharacterCreationTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld;
	UShadowGodsProgressionSubsystem* Progression = TestWorld.GameInstance->GetSubsystem<UShadowGodsProgressionSubsystem>();
	AShadowGodsPlayerCharacter* Pawn = TestWorld.Spawn<AShadowGodsPlayerCharacter>(FVector(0.f, 0.f, 100.f));
	AShadowGodsPlayerState* PlayerState = TestWorld.Spawn<AShadowGodsPlayerState>();
	if (!TestNotNull(TEXT("Progression subsystem"), Progression) || !Pawn || !PlayerState)
	{
		return false;
	}

	Pawn->SetPlayerState(PlayerState);
	Progression->InitializeCharacter(PlayerState, Pawn, TEXT("Race_Dwarf"), TEXT("Class_Warrior"));
	TestTrue(TEXT("Character initialized"), PlayerState->bCharacterInitialized);
	TestEqual(TEXT("Warrior max health"), Pawn->GetMaxHealth(), 160.f, 0.01f);
	TestEqual(TEXT("Dwarf poise bonus on top of Warrior poise"), Pawn->GetMaxPoise(), 90.f, 0.01f);
	TestEqual(TEXT("Starts at full health"), Pawn->GetHealth(), Pawn->GetMaxHealth(), 0.01f);
	TestTrue(TEXT("Heavy Slash learned"), PlayerState->HasUnlockedTalent(TEXT("Talent_War_HeavySlash")));
	TestTrue(TEXT("Shield Block learned"), PlayerState->HasUnlockedTalent(TEXT("Talent_War_ShieldBlock")));
	TestTrue(TEXT("Light attack bound"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::LightAttack));
	TestTrue(TEXT("Block bound"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Block));
	TestTrue(TEXT("Dodge bound"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Dodge));
	TestTrue(TEXT("Potion bound"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::UseItem));
	TestTrue(TEXT("Starting kit"), PlayerState->InventoryComponent->HasItem(TEXT("Item_Longsword")));
	TestEqual(TEXT("Warrior + Longsword attack power"), Pawn->GetAbilitySystemComponent()->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetAttackPowerAttribute()), 8.f, 0.01f);
	TestEqual(TEXT("Warrior + Dwarf + Kite Shield + Chainmail defense"), Pawn->GetAbilitySystemComponent()->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetDefenseAttribute()), 8.f, 0.01f);
	TestEqual(TEXT("Three items equipped"), Pawn->GetEquippedItemIDs().Num(), 3);

	// A worse item in a slot changes nothing; it isn't swapped in.
	PlayerState->InventoryComponent->AddItem(TEXT("Item_ShortSword"), 1);
	TestEqual(TEXT("Short Sword doesn't replace the Longsword"), Pawn->GetAbilitySystemComponent()->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetAttackPowerAttribute()), 8.f, 0.01f);
	// Losing the Longsword falls back to the Short Sword.
	PlayerState->InventoryComponent->RemoveItem(TEXT("Item_Longsword"), 1);
	Pawn->RefreshEquipment();
	TestEqual(TEXT("Short Sword equipped when it is the best left"), Pawn->GetAbilitySystemComponent()->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetAttackPowerAttribute()), 7.f, 0.01f);

	// Purchase rules.
	TestFalse(TEXT("No points: can't buy"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_War_ShieldBash")));
	PlayerState->TalentPoints = 10;
	TestFalse(TEXT("Other class's tree: refused"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_Cle_AuraOfWater")));
	TestFalse(TEXT("Missing prerequisite: refused"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_War_Unstoppable")));
	TestFalse(TEXT("Quest-gated: refused before the quest"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_Shared_ShadowMantle")));
	TestTrue(TEXT("Shield Bash: bought"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_War_ShieldBash")));
	TestEqual(TEXT("Shield Bash cost 2 points"), PlayerState->TalentPoints, 8);
	TestTrue(TEXT("Shield Bash bound to Ability1"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Ability1));
	TestFalse(TEXT("Can't buy twice"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_War_ShieldBash")));

	// Levelling.
	const float HealthBefore = Pawn->GetMaxHealth();
	Progression->AddExperience(PlayerState, 300);
	TestEqual(TEXT("300 XP reaches level 3"), PlayerState->CharacterLevel, 3);
	TestEqual(TEXT("Each level grants a talent point"), PlayerState->TalentPoints, 10);
	TestTrue(TEXT("Levels raise max health"), Pawn->GetMaxHealth() > HealthBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsQuestChainTest, "ShadowGods.Quests.MainChainUnlocksAndEnds", ShadowGodsGameplayTests::Flags)
bool FShadowGodsQuestChainTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld;
	UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(TestWorld.World);
	UShadowGodsProgressionSubsystem* Progression = TestWorld.GameInstance->GetSubsystem<UShadowGodsProgressionSubsystem>();
	AShadowGodsPlayerCharacter* Pawn = TestWorld.Spawn<AShadowGodsPlayerCharacter>(FVector(0.f, 0.f, 100.f));
	AShadowGodsPlayerState* PlayerState = TestWorld.Spawn<AShadowGodsPlayerState>();
	if (!TestNotNull(TEXT("Quest subsystem"), Quests) || !Progression || !Pawn || !PlayerState)
	{
		return false;
	}
	Pawn->SetPlayerState(PlayerState);
	Progression->InitializeCharacter(PlayerState, Pawn, TEXT("Race_Human"), TEXT("Class_Warrior"));
	Quests->InitializeForPlayer(PlayerState);

	auto StateOf = [PlayerState](const TCHAR* QuestID)
	{
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		return Entry ? Entry->State : EShadowGodsQuestState::Locked;
	};

	TestEqual(TEXT("Opening quest is active"), StateOf(TEXT("Quest_HeraldSummons")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("Beast hunt waits for the Herald"), StateOf(TEXT("Quest_BeastHunt")), EShadowGodsQuestState::Locked);

	TArray<FString> Lines;
	Quests->NotifyTalkedTo(PlayerState, TEXT("npc_eric_herald"), TEXT("Eric's Herald"), Lines);
	TestEqual(TEXT("Talking to the Herald completes the summons"), StateOf(TEXT("Quest_HeraldSummons")), EShadowGodsQuestState::Completed);
	TestTrue(TEXT("The Herald says something"), Lines.Num() > 0);
	TestEqual(TEXT("Beast hunt unlocked"), StateOf(TEXT("Quest_BeastHunt")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("Sunken Field unlocked"), StateOf(TEXT("Quest_SunkenField")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("Cleric-only trial stays locked for a Warrior"), StateOf(TEXT("Quest_FaithTrial")), EShadowGodsQuestState::Locked);
	TestTrue(TEXT("Summons reward: quest tag set"), PlayerState->HasCompletedQuest(FGameplayTag::RequestGameplayTag(TEXT("Quest_HeraldSummons"))));

	Lines.Reset();
	Quests->NotifyTalkedTo(PlayerState, TEXT("npc_eric_herald"), TEXT("Eric's Herald"), Lines);
	TestEqual(TEXT("Audience is not available yet"), StateOf(TEXT("Quest_EricAudience")), EShadowGodsQuestState::Locked);

	Quests->ForceCompleteQuest(PlayerState, TEXT("Quest_SunkenField"));
	TestEqual(TEXT("Barrow unlocked by the Sunken Field"), StateOf(TEXT("Quest_AshgraveBarrow")), EShadowGodsQuestState::Active);
	Quests->ForceCompleteQuest(PlayerState, TEXT("Quest_BeastHunt"));
	TestTrue(TEXT("Beast hunt opens the Beastform unlock condition"), Progression->EvaluateUnlockCondition(PlayerState, TEXT("UC_BeastHunt_Complete")));
	Quests->ForceCompleteQuest(PlayerState, TEXT("Quest_AshgraveBarrow"));
	TestEqual(TEXT("Audience unlocked"), StateOf(TEXT("Quest_EricAudience")), EShadowGodsQuestState::Active);
	TestFalse(TEXT("Not finished before the audience"), PlayerState->bCompletedVerticalSlice);

	Quests->NotifyTalkedTo(PlayerState, TEXT("npc_eric_herald"), TEXT("Eric's Herald"), Lines);
	TestTrue(TEXT("Audience ends the vertical slice"), PlayerState->bCompletedVerticalSlice);
	TestTrue(TEXT("Every required quest is done"), Quests->HasCompletedRequiredQuests(PlayerState));
	TestTrue(TEXT("Shadow Mantle granted by the audience"), PlayerState->HasUnlockedTalent(TEXT("Talent_Shared_ShadowMantle")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsTownRouteTest, "ShadowGods.World.FallbackRoutesClearTheTown", ShadowGodsGameplayTests::Flags)
bool FShadowGodsTownRouteTest::RunTest(const FString& Parameters)
{
	// Agents without a navmesh (a network client's bot) walk the slice's fallback routes leg by
	// leg: through the town wall's gates, along the main streets, round the citadel's crag. No leg
	// may cut through a house, the wall, the crag, the stair or the square's furniture. Checked on
	// the level ground in and round the town (out in the hills a sweep at a fixed height would hit
	// the slopes).
	using namespace ShadowGodsSliceLayout;
	FShadowGodsTestWorld TestWorld(true);
	const UShadowGodsSliceWorldSubsystem* Slice = TestWorld.World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	if (!TestNotNull(TEXT("Slice subsystem"), Slice) || !TestTrue(TEXT("Slice is active"), Slice->IsSliceActive()))
	{
		return false;
	}
	const FName Places[] = {
		UShadowGodsSliceWorldSubsystem::POI_PlayerStart, UShadowGodsSliceWorldSubsystem::POI_Millhaven, UShadowGodsSliceWorldSubsystem::POI_Herald,
		UShadowGodsSliceWorldSubsystem::POI_MillhavenShrine, UShadowGodsSliceWorldSubsystem::POI_Trader, UShadowGodsSliceWorldSubsystem::POI_SunkenField,
		UShadowGodsSliceWorldSubsystem::POI_Thornhollow, UShadowGodsSliceWorldSubsystem::POI_Duskwatch, UShadowGodsSliceWorldSubsystem::POI_AshgraveEntrance,
	};
	TArray<FVector> Starts;
	for (const FName& Place : Places)
	{
		FVector Location;
		if (TestTrue(FString::Printf(TEXT("%s exists"), *Place.ToString()), Slice->GetPointOfInterest(Place, Location)))
		{
			Starts.Add(Location);
		}
	}
	// And from the main streets, where a bot may be after a detour.
	Starts.Add(FVector(4200.f, 0.f, 100.f));
	Starts.Add(FVector(0.f, 4200.f, 100.f));
	Starts.Add(FVector(-4200.f, 0.f, 100.f));
	Starts.Add(FVector(0.f, -6200.f, 100.f));

	const float Level = CityWallRadius + 1800.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShadowGodsTownRoute), false);
	const FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	int32 Legs = 0;
	for (const FVector& Start : Starts)
	{
		for (const FName& Goal : Places)
		{
			TArray<FVector> Route;
			Slice->GetRoute(Start, Goal, Route);
			FVector Previous = Start;
			for (const FVector& Point : Route)
			{
				if (FVector2D(Previous).Size() < Level && FVector2D(Point).Size() < Level && FVector::Dist2D(Previous, Point) > 1.f)
				{
					++Legs;
					FHitResult Hit;
					const FVector A(Previous.X, Previous.Y, 120.f);
					const FVector B(Point.X, Point.Y, 120.f);
					if (TestWorld.World->SweepSingleByObjectType(Hit, A, B, FQuat::Identity, Statics, FCollisionShape::MakeCapsule(34.f, 70.f), Params) && !Hit.bStartPenetrating)
					{
						AddError(FString::Printf(TEXT("Route from %s to %s: leg %s -> %s runs into %s at %s"),
							*Start.ToCompactString(), *Goal.ToString(), *A.ToCompactString(), *B.ToCompactString(), *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToCompactString()));
					}
				}
				Previous = Point;
			}
		}
	}
	TestTrue(TEXT("Some legs were checked"), Legs > 50);

	// Into and out of the barrow's side chamber, through its own doorway: no leg crosses its wall.
	{
		const FVector Antechamber(BarrowNorthX - 300.f, -400.f, 100.f);
		const FVector SideChamber(BarrowNorthX - 1050.f, 1000.f, 100.f);
		const FVector Outside(BarrowNorthX + 1200.f, 0.f, 100.f);
		for (const TPair<FVector, FVector>& Trip : TArray<TPair<FVector, FVector>>{ { Antechamber, SideChamber }, { SideChamber, Antechamber }, { Outside, SideChamber }, { SideChamber, Outside } })
		{
			TArray<FVector> Route;
			Slice->GetRouteToLocation(Trip.Key, Trip.Value, Route);
			FVector Previous = Trip.Key;
			for (const FVector& Point : Route)
			{
				FHitResult Hit;
				if (TestWorld.World->SweepSingleByObjectType(Hit, FVector(Previous.X, Previous.Y, 120.f), FVector(Point.X, Point.Y, 120.f), FQuat::Identity, Statics, FCollisionShape::MakeCapsule(34.f, 70.f), Params) && !Hit.bStartPenetrating)
				{
					AddError(FString::Printf(TEXT("Barrow route %s -> %s: leg %s -> %s runs into %s"), *Trip.Key.ToCompactString(), *Trip.Value.ToCompactString(), *Previous.ToCompactString(), *Point.ToCompactString(), *GetNameSafe(Hit.GetActor())));
				}
				Previous = Point;
			}
		}
	}

	// Up Duskwatch's platform only by its ramp: from beside the ramp, back to its foot first.
	{
		TArray<FVector> Route;
		Slice->GetRoute(FVector(TowerPlatformCenter.X - TowerPlatformHalfSize - 40.f, RampHalfWidth + 40.f, 100.f), UShadowGodsSliceWorldSubsystem::POI_DuskwatchTop, Route);
		TestTrue(TEXT("From beside the ramp, the way up starts at its foot"), Route.Num() > 0 && Route[0].X < RampStartX);
	}

	// The autoplay bot replans every couple of seconds from wherever it has got to: walking each
	// route that way must arrive, not go back and forth (a detour taken on every replan did).
	for (const FVector& Start : Starts)
	{
		for (const FName& Goal : Places)
		{
			FVector GoalLocation;
			Slice->GetPointOfInterest(Goal, GoalLocation);
			FVector Position = Start;
			bool bArrived = false;
			for (int32 Step = 0; Step < 1200 && !bArrived; ++Step)
			{
				TArray<FVector> Route;
				Slice->GetRoute(Position, Goal, Route);
				int32 Index = 0;
				while (Index < Route.Num() - 1 && FVector::Dist2D(Position, Route[Index]) < 120.f)
				{
					++Index;
				}
				if (Route.Num() == 0)
				{
					break;
				}
				// Two seconds of walking (and a bit), then replan. The walk itself is swept too.
				const FVector Before = Position;
				for (int32 Stride = 0; Stride < 12 && Index < Route.Num(); ++Stride)
				{
					const FVector ToNext = (Route[Index] - Position) * FVector(1.f, 1.f, 0.f);
					if (ToNext.Size() <= 60.f)
					{
						Position = FVector(Route[Index].X, Route[Index].Y, Position.Z);
						++Index;
					}
					else
					{
						Position += ToNext.GetSafeNormal() * 60.f;
					}
				}
				FHitResult Hit;
				if (FVector2D(Before).Size() < Level && FVector2D(Position).Size() < Level
					&& TestWorld.World->SweepSingleByObjectType(Hit, FVector(Before.X, Before.Y, 120.f), FVector(Position.X, Position.Y, 120.f), FQuat::Identity, Statics, FCollisionShape::MakeCapsule(34.f, 70.f), Params)
					&& !Hit.bStartPenetrating)
				{
					AddError(FString::Printf(TEXT("Replanning from %s to %s walks into %s at %s"), *Start.ToCompactString(), *Goal.ToString(), *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToCompactString()));
					break;
				}
				bArrived = FVector::Dist2D(Position, GoalLocation) < 200.f;
			}
			TestTrue(FString::Printf(TEXT("Replanning from %s reaches %s (ended at %s)"), *Start.ToCompactString(), *Goal.ToString(), *Position.ToCompactString()), bArrived);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsSliceBuildTest, "ShadowGods.World.SliceBuildsWithEveryEncounter", ShadowGodsGameplayTests::Flags)
bool FShadowGodsSliceBuildTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld(true);
	const UShadowGodsSliceWorldSubsystem* Slice = TestWorld.World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	if (!TestNotNull(TEXT("Slice subsystem"), Slice))
	{
		return false;
	}
	TestTrue(TEXT("Slice is active in an empty map"), Slice->IsSliceActive());

	int32 PlayerStarts = 0;
	for (TActorIterator<APlayerStart> It(TestWorld.World); It; ++It)
	{
		++PlayerStarts;
	}
	TestEqual(TEXT("One player start"), PlayerStarts, 1);

	TMap<FName, int32> EncounterCounts;
	TMap<FName, int32> EnemyCounts;
	for (TActorIterator<AShadowGodsEnemyCharacterBase> It(TestWorld.World); It; ++It)
	{
		++EncounterCounts.FindOrAdd(It->EncounterID);
		++EnemyCounts.FindOrAdd(It->EnemyID);
	}
	TestEqual(TEXT("Sunken Field has the 3 Wights its quest needs"), EncounterCounts.FindRef(TEXT("Encounter_SunkenField")), 3);
	TestEqual(TEXT("Duskwatch has the 2 cultists its quest needs"), EncounterCounts.FindRef(TEXT("Encounter_Duskwatch")), 2);
	TestEqual(TEXT("One Beastkin Alpha"), EnemyCounts.FindRef(TEXT("Enemy_Beastkin_Alpha")), 1);
	TestEqual(TEXT("One Barrow Warden"), EnemyCounts.FindRef(TEXT("Enemy_Barrow_Warden")), 1);

	TSet<FName> NpcIds;
	for (TActorIterator<AShadowGodsNPCActor> It(TestWorld.World); It; ++It)
	{
		NpcIds.Add(It->QuestNpcID);
	}
	TestTrue(TEXT("Eric's Herald is placed"), NpcIds.Contains(TEXT("npc_eric_herald")));
	TestTrue(TEXT("The trader is placed"), NpcIds.Contains(TEXT("npc_millhaven_trader")));
	TestTrue(TEXT("The shrine is placed"), NpcIds.Contains(TEXT("npc_millhaven_shrine")));

	// Galeport: its people, both ferry masters, and every encounter its quests count on.
	for (const TCHAR* Id : { TEXT("npc_ferry_vale"), TEXT("npc_ferry_galeport"), TEXT("npc_galeport_mayor"), TEXT("npc_galeport_harbormaster"), TEXT("npc_galeport_commodore"),
		TEXT("npc_galeport_alchemist"), TEXT("npc_galeport_shipwright"), TEXT("npc_galeport_chandler"), TEXT("npc_galeport_lamplighter"), TEXT("npc_galeport_cartographer"),
		TEXT("npc_galeport_innkeeper"), TEXT("npc_galeport_tollwarden"), TEXT("npc_galeport_shrine"), TEXT("npc_galeport_beacon"),
		TEXT("npc_galeport_shipbroker"), TEXT("npc_dockhand_duskwatch"), TEXT("npc_dockhand_ashgrave") })
	{
		TestTrue(FString::Printf(TEXT("%s is placed"), Id), NpcIds.Contains(Id));
	}

	// Every mooring is kept by its keeper; the shipbroker sells the shipyard's ships.
	for (const FShadowGodsMooring& Mooring : UShadowGodsVoyageSubsystem::GetMoorings())
	{
		bool bKept = false;
		for (TActorIterator<AShadowGodsNPCActor> It(TestWorld.World); It; ++It)
		{
			bKept |= It->QuestNpcID == Mooring.KeeperID && It->MooringID == Mooring.LandingID
				&& (It->NpcRole == EShadowGodsNpcRole::Ferry || It->NpcRole == EShadowGodsNpcRole::Dockhand);
		}
		TestTrue(FString::Printf(TEXT("%s is kept by %s"), *Mooring.Name, *Mooring.KeeperID.ToString()), bKept);
	}
	for (TActorIterator<AShadowGodsNPCActor> It(TestWorld.World); It; ++It)
	{
		if (It->QuestNpcID == TEXT("npc_galeport_shipbroker"))
		{
			TestEqual(TEXT("The shipbroker keeps the shipyard's shop"), It->GetVendor()->ShopID, FName(TEXT("Shop_Galeport_Shipyard")));
			TestTrue(TEXT("The shipbroker sells"), It->NpcRole == EShadowGodsNpcRole::Vendor);
		}
	}
	for (const TCHAR* Encounter : { TEXT("Encounter_EastPierRaid"), TEXT("Encounter_WestPierRaid"), TEXT("Encounter_AetherWraiths"), TEXT("Encounter_Smugglers"), TEXT("Encounter_GuildTrial") })
	{
		TestEqual(FString::Printf(TEXT("%s has the 3 enemies its quest needs"), Encounter), EncounterCounts.FindRef(Encounter), 3);
	}
	TestEqual(TEXT("One Captain Vex"), EnemyCounts.FindRef(TEXT("Enemy_PirateLord")), 1);
	TestEqual(TEXT("One Iron Mags"), EnemyCounts.FindRef(TEXT("Enemy_Duelist")), 1);

	// Nobody stands inside a wall: each NPC and enemy has room for a capsule where it was placed.
	FCollisionQueryParams Overlap(SCENE_QUERY_STAT(ShadowGodsPlacement), false);
	const FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	for (TActorIterator<AShadowGodsNPCActor> It(TestWorld.World); It; ++It)
	{
		TestFalse(FString::Printf(TEXT("%s stands clear of walls"), *It->DisplayName),
			TestWorld.World->OverlapAnyTestByObjectType(It->GetActorLocation(), FQuat::Identity, Statics, FCollisionShape::MakeCapsule(30.f, 60.f), Overlap));
	}

	// Every quest's waypoint must be a real point of interest.
	if (const UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(TestWorld.World))
	{
		for (const FName& QuestID : Quests->GetQuestOrder())
		{
			const FST_QuestDefinition* Quest = Quests->FindQuest(QuestID);
			FVector Location;
			TestTrue(FString::Printf(TEXT("Quest %s waypoint %s exists"), *QuestID.ToString(), Quest ? *Quest->ObjectiveLocationID.ToString() : TEXT("?")),
				Quest && Slice->GetPointOfInterest(Quest->ObjectiveLocationID, Location));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsPromotionTest, "ShadowGods.Progression.SailorRisesToCaptain", ShadowGodsGameplayTests::Flags)
bool FShadowGodsPromotionTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld;
	UShadowGodsProgressionSubsystem* Progression = TestWorld.GameInstance->GetSubsystem<UShadowGodsProgressionSubsystem>();
	UShadowGodsQuestSubsystem* Quests = UShadowGodsQuestSubsystem::Get(TestWorld.World);
	AShadowGodsPlayerCharacter* Pawn = TestWorld.Spawn<AShadowGodsPlayerCharacter>(FVector(0.f, 0.f, 100.f));
	AShadowGodsPlayerState* PlayerState = TestWorld.Spawn<AShadowGodsPlayerState>();
	if (!TestNotNull(TEXT("Progression subsystem"), Progression) || !Quests || !Pawn || !PlayerState)
	{
		return false;
	}
	Pawn->SetPlayerState(PlayerState);

	// The Captain is earned, never picked.
	Progression->InitializeCharacter(PlayerState, Pawn, TEXT("Race_Human"), TEXT("Class_Captain"));
	TestFalse(TEXT("Captain can't be chosen at creation"), PlayerState->bCharacterInitialized);
	TestFalse(TEXT("Captain isn't a starting class"), Progression->GetStartingClassIDs().Contains(TEXT("Class_Captain")));
	TestTrue(TEXT("Sailor is a starting class"), Progression->GetStartingClassIDs().Contains(TEXT("Class_Sailor")));

	Progression->InitializeCharacter(PlayerState, Pawn, TEXT("Race_Human"), TEXT("Class_Sailor"));
	TestTrue(TEXT("Sailor created"), PlayerState->bCharacterInitialized);
	TestEqual(TEXT("Sailor max health"), Pawn->GetMaxHealth(), 140.f, 0.01f);
	TestTrue(TEXT("Cutlass in hand"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::LightAttack));
	TestTrue(TEXT("Pistol on Ability1"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Ability1));
	TestTrue(TEXT("Starting jacket"), PlayerState->InventoryComponent->HasItem(TEXT("Item_SailorsJacket")));
	const float DefenseBefore = Pawn->GetAbilitySystemComponent()->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetDefenseAttribute());
	PlayerState->TalentPoints = 4;
	TestTrue(TEXT("Boarding Hook bought as a Sailor"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_Sai_BoardingHook")));
	TestFalse(TEXT("Captain's tree is closed to a Sailor"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_Cap_CaptainsPresence")));
	TestFalse(TEXT("No promotion to a starting class"), Progression->PromoteClass(PlayerState, Pawn, TEXT("Class_Sailor")));

	// The Guild's chain: an earlier kill of Captain Vex counts when the quest that wants her opens.
	Quests->InitializeForPlayer(PlayerState);
	auto StateOf = [PlayerState](const TCHAR* QuestID)
	{
		const FShadowGodsQuestProgress* Entry = PlayerState->FindQuestProgress(QuestID);
		return Entry ? Entry->State : EShadowGodsQuestState::Locked;
	};
	TArray<FString> Lines;
	Quests->NotifyTalkedTo(PlayerState, TEXT("npc_eric_herald"), TEXT("Eric's Herald"), Lines);
	TestEqual(TEXT("The passage to Galeport opens after the Herald"), StateOf(TEXT("Quest_GaleportPassage")), EShadowGodsQuestState::Active);
	Quests->ForceCompleteQuest(PlayerState, TEXT("Quest_GaleportPassage"));
	TestEqual(TEXT("Sailors can sign on"), StateOf(TEXT("Quest_Sai_SignOn")), EShadowGodsQuestState::Active);
	PlayerState->KillCredits.Add(TEXT("Enemy_PirateLord"));
	for (const TCHAR* QuestID : { TEXT("Quest_Sai_SignOn"), TEXT("Quest_Sai_Ropes"), TEXT("Quest_Sai_Trial"), TEXT("Quest_Sai_Winds") })
	{
		Quests->ForceCompleteQuest(PlayerState, QuestID);
		TestEqual(FString::Printf(TEXT("%s completed"), QuestID), StateOf(QuestID), EShadowGodsQuestState::Completed);
	}
	TestEqual(TEXT("Vex already fell: the hunt for her completes at once"), StateOf(TEXT("Quest_Sai_Vex")), EShadowGodsQuestState::Completed);
	TestEqual(TEXT("The commission is waiting"), StateOf(TEXT("Quest_Sai_Commission")), EShadowGodsQuestState::Active);
	TestEqual(TEXT("No command before the commission"), StateOf(TEXT("Quest_Cap_FirstCommand")), EShadowGodsQuestState::Locked);

	const float HealthBefore = Pawn->GetMaxHealth();
	Quests->ForceCompleteQuest(PlayerState, TEXT("Quest_Sai_Commission"));
	TestEqual(TEXT("Promoted to Captain"), PlayerState->ClassID, FName(TEXT("Class_Captain")));
	// The Captain's +25 adds to the Sailor's health (the commission's experience may add a level on top).
	TestTrue(TEXT("Promotion adds to the Sailor's health"), Pawn->GetMaxHealth() >= HealthBefore + 25.f - 0.01f);
	TestTrue(TEXT("Broadside learned"), PlayerState->HasUnlockedTalent(TEXT("Talent_Cap_Broadside")));
	TestTrue(TEXT("Broadside on Ability4"), Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Ability4));
	TestTrue(TEXT("The Sailor's talents are kept"), PlayerState->HasUnlockedTalent(TEXT("Talent_Sai_BoardingHook")) && Pawn->HasAbilityForInput(EShadowGodsAbilityInputID::Ability2));
	TestTrue(TEXT("The greatcoat is given"), PlayerState->InventoryComponent->HasItem(TEXT("Item_CaptainsGreatcoat")));
	TestTrue(TEXT("The greatcoat is worn (more defense)"), Pawn->GetAbilitySystemComponent()->GetNumericAttribute(UShadowGodsCoreAttributeSet::GetDefenseAttribute()) > DefenseBefore + 2.f);
	TestEqual(TEXT("The first command opens for the new Captain"), StateOf(TEXT("Quest_Cap_FirstCommand")), EShadowGodsQuestState::Active);
	PlayerState->TalentPoints = FMath::Max(PlayerState->TalentPoints, 3);
	TestTrue(TEXT("Captain's tree opens"), Progression->RequestPurchaseTalent(PlayerState, Pawn, TEXT("Talent_Cap_CaptainsPresence")));
	TestFalse(TEXT("No second promotion"), Progression->PromoteClass(PlayerState, Pawn, TEXT("Class_Captain")));

	// The first command is a ship of one's own: Kael hands over the Wren's Lantern.
	Lines.Reset();
	Quests->NotifyTalkedTo(PlayerState, TEXT("npc_galeport_shipwright"), TEXT("Shipwright Dorrit Kael"), Lines);
	TestEqual(TEXT("The first command is taken"), StateOf(TEXT("Quest_Cap_FirstCommand")), EShadowGodsQuestState::Completed);
	TestEqual(TEXT("The Wren's Lantern is the Captain's"), PlayerState->InventoryComponent->GetItemQuantity(TEXT("Vessel_WrensLantern")), 1);
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(TestWorld.World);
	const FShadowGodsVesselInfo* Flagship = Data ? ShadowGodsVessels::GetFlagship(PlayerState->InventoryComponent, Data->GetItems()) : nullptr;
	TestTrue(TEXT("...and flies the Captain's flag"), Flagship && Flagship->ItemID == TEXT("Vessel_WrensLantern"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsGaleportRouteTest, "ShadowGods.World.GaleportRoutesClearTheCity", ShadowGodsGameplayTests::Flags)
bool FShadowGodsGaleportRouteTest::RunTest(const FString& Parameters)
{
	// Agents without a navmesh walk Galeport's streets leg by leg; no leg may cut through a house,
	// a landmark, the rim's balustrade or a rail. Legs up the crag stair are left out (the sweep
	// is at a fixed height above the plateau).
	using namespace ShadowGodsSliceLayout;
	FShadowGodsTestWorld TestWorld(true);
	const UShadowGodsSliceWorldSubsystem* Slice = TestWorld.World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	if (!TestNotNull(TEXT("Slice subsystem"), Slice) || !TestTrue(TEXT("Slice is active"), Slice->IsSliceActive()))
	{
		return false;
	}
	const ShadowGodsGaleport::FPlan& Plan = ShadowGodsGaleport::GetPlan();
	TestTrue(TEXT("Galeport has landmarks"), Plan.LandmarkCount >= 10);
	TestTrue(TEXT("Galeport has streets of houses"), Plan.Buildings.Num() - Plan.LandmarkCount >= 30);

	TArray<FName> Places;
	Plan.Places.GetKeys(Places);
	Places.Remove(TEXT("POI_GaleportCrag"));
	TArray<FVector> Starts;
	for (const FName& Place : Places)
	{
		FVector Location;
		if (TestTrue(FString::Printf(TEXT("%s exists"), *Place.ToString()), Slice->GetPointOfInterest(Place, Location)))
		{
			TestTrue(FString::Printf(TEXT("%s is on Galeport"), *Place.ToString()), ShadowGodsGaleport::IsOnGaleport(Location));
			Starts.Add(Location);
		}
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShadowGodsGaleportRoute), false);
	const FCollisionObjectQueryParams Statics(ECC_WorldStatic);
	const float SweepZ = GaleportHeight + 120.f;
	auto Flat = [](const FVector& Point) { return ShadowGodsGaleport::FloorHeightAt(ShadowGodsGaleport::ToLocal(Point)) <= 0.f; };
	int32 Legs = 0;
	for (const FVector& Start : Starts)
	{
		for (const FName& Goal : Places)
		{
			TArray<FVector> Route;
			Slice->GetRoute(Start, Goal, Route);
			FVector Previous = Start;
			for (const FVector& Point : Route)
			{
				if (Flat(Previous) && Flat(Point) && FVector::Dist2D(Previous, Point) > 1.f)
				{
					++Legs;
					FHitResult Hit;
					if (TestWorld.World->SweepSingleByObjectType(Hit, FVector(Previous.X, Previous.Y, SweepZ), FVector(Point.X, Point.Y, SweepZ), FQuat::Identity, Statics, FCollisionShape::MakeCapsule(34.f, 70.f), Params) && !Hit.bStartPenetrating)
					{
						AddError(FString::Printf(TEXT("Galeport route from %s to %s: leg %s -> %s runs into %s at %s"),
							*Start.ToCompactString(), *Goal.ToString(), *Previous.ToCompactString(), *Point.ToCompactString(), *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToCompactString()));
					}
				}
				Previous = Point;
			}
		}
	}
	TestTrue(TEXT("Some legs were checked"), Legs > 200);

	// Replanning every couple of seconds from wherever the agent has got to arrives.
	for (const FVector& Start : Starts)
	{
		for (const FName& Goal : Places)
		{
			FVector GoalLocation;
			Slice->GetPointOfInterest(Goal, GoalLocation);
			FVector Position = Start;
			bool bArrived = false;
			for (int32 Step = 0; Step < 600 && !bArrived; ++Step)
			{
				TArray<FVector> Route;
				Slice->GetRoute(Position, Goal, Route);
				int32 Index = 0;
				while (Index < Route.Num() - 1 && FVector::Dist2D(Position, Route[Index]) < 120.f)
				{
					++Index;
				}
				if (Route.Num() == 0)
				{
					break;
				}
				for (int32 Stride = 0; Stride < 12 && Index < Route.Num(); ++Stride)
				{
					const FVector ToNext = (Route[Index] - Position) * FVector(1.f, 1.f, 0.f);
					if (ToNext.Size() <= 60.f)
					{
						Position = FVector(Route[Index].X, Route[Index].Y, Position.Z);
						++Index;
					}
					else
					{
						Position += ToNext.GetSafeNormal() * 60.f;
					}
				}
				bArrived = FVector::Dist2D(Position, GoalLocation) < 200.f;
			}
			TestTrue(FString::Printf(TEXT("Replanning from %s reaches %s (ended at %s)"), *Start.ToCompactString(), *Goal.ToString(), *Position.ToCompactString()), bArrived);
		}
	}

	// Between the Vale and Galeport the way runs through both of the ferry's landings.
	FVector ValeLanding, SummitLanding, Square, Herald;
	Slice->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_FerryVale, ValeLanding);
	Slice->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_GaleportFerry, SummitLanding);
	Slice->GetPointOfInterest(TEXT("POI_GaleportMayor"), Square);
	Slice->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_Herald, Herald);
	auto Passes = [](const TArray<FVector>& Route, const FVector& Point)
	{
		return Route.ContainsByPredicate([&Point](const FVector& Waypoint) { return FVector::Dist2D(Waypoint, Point) < 10.f; });
	};
	TArray<FVector> Up, Down;
	Slice->GetRouteToLocation(Herald, Square, Up);
	Slice->GetRouteToLocation(Square, Herald, Down);
	TestTrue(TEXT("Up to Galeport by the Vale's landing"), Passes(Up, ValeLanding));
	TestTrue(TEXT("Up to Galeport through the Grand Pier's landing"), Passes(Up, SummitLanding));
	TestTrue(TEXT("Down to the Vale through the Grand Pier's landing"), Passes(Down, SummitLanding));
	TestTrue(TEXT("Down to the Vale by the Vale's landing"), Passes(Down, ValeLanding));
	TestTrue(TEXT("The summit is high above the Vale"), SummitLanding.Z > ValeLanding.Z + GaleportHeight * 0.9f);
	return true;
}

// --- Ships of one's own ----------------------------------------------------------------------------

namespace ShadowGodsShipTests
{
	/** A rectangle's four corners in the XY plane. */
	using FQuad = TArray<FVector2D>;

	/** Separating axes: do the convex quads come within Margin of each other? */
	bool Overlap(const FQuad& First, const FQuad& Second, float Margin)
	{
		for (const FQuad* Quad : { &First, &Second })
		{
			for (int32 Index = 0; Index < Quad->Num(); ++Index)
			{
				const FVector2D Edge = (*Quad)[(Index + 1) % Quad->Num()] - (*Quad)[Index];
				const FVector2D Axis = FVector2D(-Edge.Y, Edge.X).GetSafeNormal();
				double MinA = TNumericLimits<double>::Max(), MaxA = TNumericLimits<double>::Lowest();
				double MinB = MinA, MaxB = MaxA;
				for (const FVector2D& Point : First)
				{
					MinA = FMath::Min(MinA, FVector2D::DotProduct(Point, Axis));
					MaxA = FMath::Max(MaxA, FVector2D::DotProduct(Point, Axis));
				}
				for (const FVector2D& Point : Second)
				{
					MinB = FMath::Min(MinB, FVector2D::DotProduct(Point, Axis));
					MaxB = FMath::Max(MaxB, FVector2D::DotProduct(Point, Axis));
				}
				if (MaxA + Margin < MinB || MaxB + Margin < MinA)
				{
					return false;
				}
			}
		}
		return true;
	}

	/** The XY footprint of a box (in Frame's space) in the world. */
	FQuad Footprint(const FTransform& Frame, const FVector2D& Min, const FVector2D& Max)
	{
		FQuad Quad;
		for (const FVector2D& Corner : { Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y) })
		{
			Quad.Add(FVector2D(Frame.TransformPosition(FVector(Corner, 0.f))));
		}
		return Quad;
	}

	FQuad BerthFootprint(const ShadowGodsGaleport::FBerth& Berth, const FTransform& DeckFrame)
	{
		const float Near = Berth.Side * Berth.LateralNear;
		const float Far = Berth.Side * Berth.LateralFar;
		return Footprint(DeckFrame, FVector2D(Berth.AlongStart, FMath::Min(Near, Far)), FVector2D(Berth.AlongEnd, FMath::Max(Near, Far)));
	}

	/** The players' ship: built at her size, her box in ship space. */
	FBox FallbackBounds(const FShadowGodsVesselInfo& Vessel)
	{
		FShadowGodsMeshBuilder Builder;
		FShadowGodsSliceArt::AddVesselFallback(Builder, Vessel);
		return Builder.GetBounds();
	}

	/** A kit ship's mesh from the art plugin, when it is mounted (UE_ADDITIONAL_PLUGIN_PATHS); else null. */
	UStaticMesh* LoadKit(const FString& ObjectPath)
	{
		return LoadObject<UStaticMesh>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** About MaxCount of a kit mesh's vertices (its render mesh's), or none when they aren't readable. */
	TArray<FVector> KitVertices(const UStaticMesh& Mesh, int32 MaxCount = 40000)
	{
		TArray<FVector> Vertices;
		const FStaticMeshRenderData* Data = Mesh.GetRenderData();
		if (!Data || Data->LODResources.Num() == 0)
		{
			return Vertices;
		}
		const FPositionVertexBuffer& Positions = Data->LODResources[0].VertexBuffers.PositionVertexBuffer;
		if (!Positions.GetVertexData() || Positions.GetNumVertices() == 0)
		{
			return Vertices;
		}
		const uint32 Stride = FMath::Max<uint32>(1, Positions.GetNumVertices() / MaxCount);
		for (uint32 Index = 0; Index < Positions.GetNumVertices(); Index += Stride)
		{
			Vertices.Add(FVector(Positions.VertexPosition(Index)));
		}
		return Vertices;
	}

	/** How far a ship's lowest point clears the ground beneath it, vertex by vertex (in Frame's space). */
	float ClearanceAboveCliff(const FTransform& Frame, const TArray<FVector>& Vertices)
	{
		float Clearance = TNumericLimits<float>::Max();
		for (const FVector& Vertex : Vertices)
		{
			const FVector Point = Frame.TransformPosition(Vertex);
			Clearance = FMath::Min(Clearance, static_cast<float>(Point.Z) - ShadowGodsSliceLayout::GetGroundHeight(FVector2D(Point)));
		}
		return Clearance;
	}

	/** How many of a ship's vertices (in Frame's space) come within Margin of a deck (from under its beams to Height above it). */
	int32 VerticesOverDeck(const FTransform& Frame, const TArray<FVector>& Vertices, const ShadowGodsGaleport::FDeck& Deck, float Margin, float Height)
	{
		const FTransform ToDeck = Frame.GetRelativeTransform(ShadowGodsGaleport::GetDeckFrame(Deck));
		int32 Count = 0;
		for (const FVector& Vertex : Vertices)
		{
			const FVector Point = ToDeck.TransformPosition(Vertex);
			Count += (Point.X > -Margin && Point.X < Deck.Length() + Margin && FMath::Abs(Point.Y) < Deck.HalfWidth + Margin && Point.Z > -150.f && Point.Z < Height) ? 1 : 0;
		}
		return Count;
	}

	/** The cliff's highest point under a box (in Frame's space) at Height (its bottom), and how far below it that point is. */
	float ClearanceAboveCliff(const FTransform& Frame, const FBox& Bounds)
	{
		const float Keel = static_cast<float>(Frame.TransformPosition(FVector(0.f, 0.f, Bounds.Min.Z)).Z);
		float Highest = TNumericLimits<float>::Lowest();
		for (float U = 0.f; U <= 1.f; U += 0.05f)
		{
			for (float V = 0.f; V <= 1.f; V += 0.1f)
			{
				const FVector Point = Frame.TransformPosition(FVector(FMath::Lerp(Bounds.Min.X, Bounds.Max.X, U), FMath::Lerp(Bounds.Min.Y, Bounds.Max.Y, V), 0.f));
				Highest = FMath::Max(Highest, ShadowGodsSliceLayout::GetGroundHeight(FVector2D(Point)));
			}
		}
		return Keel - Highest;
	}

	const FST_ShopEntry* FindRow(const UShadowGodsVendorComponent& Shop, FName ItemID)
	{
		for (const FST_ShopEntry* Row : Shop.GetStock())
		{
			if (Row->ItemID == ItemID)
			{
				return Row;
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsShipPurchaseTest, "ShadowGods.Items.ShipPurchaseRules", ShadowGodsGameplayTests::Flags)
bool FShadowGodsShipPurchaseTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld;
	AShadowGodsNPCActor* Broker = TestWorld.Spawn<AShadowGodsNPCActor>();
	AShadowGodsNPCActor* Trader = TestWorld.Spawn<AShadowGodsNPCActor>();
	AShadowGodsPlayerState* Buyer = TestWorld.Spawn<AShadowGodsPlayerState>();
	if (!TestNotNull(TEXT("Broker"), Broker) || !Trader || !Buyer)
	{
		return false;
	}
	UShadowGodsVendorComponent& Shop = *Broker->GetVendor();
	Shop.ShopID = TEXT("Shop_Galeport_Shipyard");
	Trader->GetVendor()->ShopID = TEXT("Shop_Vale_General");
	TestEqual(TEXT("The shipyard sells the six classes"), Shop.GetStock().Num(), 6);
	UShadowGodsInventoryComponent& Hold = *Buyer->InventoryComponent;

	// Gold.
	Buyer->ClassID = TEXT("Class_Sailor");
	Buyer->Currency = 449;
	TestFalse(TEXT("449 gold doesn't buy a 450-gold Petrel"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Petrel"), 1));
	TestEqual(TEXT("A refused sale costs nothing"), Buyer->Currency, 449);
	TestFalse(TEXT("No Petrel"), Hold.HasItem(TEXT("Vessel_Petrel")));
	TestTrue(TEXT("The refusal says why"), Shop.GetPurchaseBlocker(Buyer, TEXT("Vessel_Petrel")).Contains(TEXT("afford")));
	Buyer->Currency = 500;
	TestTrue(TEXT("500 gold buys the Petrel"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Petrel"), 1));
	TestEqual(TEXT("At full price for a Sailor"), Buyer->Currency, 50);
	TestTrue(TEXT("She's in the hold"), Hold.HasItem(TEXT("Vessel_Petrel")));

	// Duplicates: one of each ship.
	Buyer->Currency = 9000;
	TestFalse(TEXT("A second Petrel is refused"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Petrel"), 1));
	TestEqual(TEXT("Still one Petrel"), Hold.GetItemQuantity(TEXT("Vessel_Petrel")), 1);
	TestTrue(TEXT("The refusal says she's owned"), Shop.GetPurchaseBlocker(Buyer, TEXT("Vessel_Petrel")).Contains(TEXT("already own")));
	TestFalse(TEXT("Two Terns at once are refused"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Tern"), 2));
	TestEqual(TEXT("Refusals cost nothing"), Buyer->Currency, 9000);

	// Class restriction: the Skua and the Albatross are for Captains.
	TestFalse(TEXT("A Sailor can't buy a Skua"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Skua"), 1));
	TestFalse(TEXT("A Sailor can't buy an Albatross"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Albatross"), 1));
	TestTrue(TEXT("The refusal names the Captain"), Shop.GetPurchaseBlocker(Buyer, TEXT("Vessel_Skua")).Contains(TEXT("Captain")));
	TestFalse(TEXT("The Wren's Lantern isn't for sale"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_WrensLantern"), 1));
	TestFalse(TEXT("A Sailor can't buy a Warrior's longsword either"), Trader->GetVendor()->ServerRequestPurchaseItem(Buyer, TEXT("Item_Longsword"), 1));
	TestTrue(TEXT("...and is told who can"), Trader->GetVendor()->GetPurchaseBlocker(Buyer, TEXT("Item_Longsword")).Contains(TEXT("Warrior")));

	// The Captain's discount: one price for the shop's list and the purchase.
	const FST_ShopEntry* SkuaRow = ShadowGodsShipTests::FindRow(Shop, TEXT("Vessel_Skua"));
	if (!TestNotNull(TEXT("The Skua is listed"), SkuaRow))
	{
		return false;
	}
	TestEqual(TEXT("A Sailor's price is the list price"), Shop.GetPrice(*SkuaRow, Buyer), 3800);
	Buyer->ClassID = TEXT("Class_Captain");
	TestEqual(TEXT("A Captain pays 25% less"), Shop.GetPrice(*SkuaRow, Buyer), 2850);
	for (const FST_ShopEntry* Row : Shop.GetStock())
	{
		TestEqual(FString::Printf(TEXT("Captain's price of %s"), *Row->ItemID.ToString()), Shop.GetPrice(*Row, Buyer), Row->Price - Row->Price / 4);
	}
	Buyer->Currency = 2849;
	TestFalse(TEXT("2849 gold is a gold short of a Captain's Skua"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Skua"), 1));
	Buyer->Currency = 2850;
	TestTrue(TEXT("A Captain buys the Skua for 2850"), Shop.ServerRequestPurchaseItem(Buyer, TEXT("Vessel_Skua"), 1));
	TestEqual(TEXT("Exactly 2850 spent"), Buyer->Currency, 0);
	if (const FST_ShopEntry* Potion = ShadowGodsShipTests::FindRow(*Trader->GetVendor(), TEXT("Item_HealingPotion")))
	{
		TestEqual(TEXT("The discount is for ships only"), Trader->GetVendor()->GetPrice(*Potion, Buyer), Potion->Price);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsFlagshipTest, "ShadowGods.Items.FlagshipAndBerthAssignment", ShadowGodsGameplayTests::Flags)
bool FShadowGodsFlagshipTest::RunTest(const FString& Parameters)
{
	FShadowGodsTestWorld TestWorld;
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(TestWorld.World);
	AShadowGodsPlayerState* First = TestWorld.Spawn<AShadowGodsPlayerState>();
	AShadowGodsPlayerState* Second = TestWorld.Spawn<AShadowGodsPlayerState>();
	if (!TestNotNull(TEXT("Data"), Data) || !First || !Second)
	{
		return false;
	}
	const UDataTable* Items = Data->GetItems();
	auto FlagshipOf = [Items](const AShadowGodsPlayerState* Player)
	{
		const FShadowGodsVesselInfo* Ship = ShadowGodsVessels::GetFlagship(Player->InventoryComponent, Items);
		return Ship ? Ship->ItemID : NAME_None;
	};

	First->InventoryComponent->AddItem(TEXT("Item_Cutlass"), 1);
	TestEqual(TEXT("No ship, no flagship"), FlagshipOf(First), FName());
	First->InventoryComponent->AddItem(TEXT("Vessel_Petrel"), 1);
	TestEqual(TEXT("A Petrel is a flagship"), FlagshipOf(First), FName(TEXT("Vessel_Petrel")));
	First->InventoryComponent->AddItem(TEXT("Vessel_Cormorant"), 1);
	First->InventoryComponent->AddItem(TEXT("Item_CaptainsGreatcoat"), 1);
	TestEqual(TEXT("The most valuable ship flies the flag"), FlagshipOf(First), FName(TEXT("Vessel_Cormorant")));
	First->InventoryComponent->RemoveItem(TEXT("Vessel_Cormorant"), 1);
	TestEqual(TEXT("Back to the Petrel without the Cormorant"), FlagshipOf(First), FName(TEXT("Vessel_Petrel")));
	Second->InventoryComponent->AddItem(TEXT("Vessel_WrensLantern"), 1);
	Second->InventoryComponent->AddItem(TEXT("Vessel_Tern"), 1);
	TestEqual(TEXT("Of two Terns, the named one flies the flag"), FlagshipOf(Second), FName(TEXT("Vessel_WrensLantern")));

	// Berths: owners in PlayerId order; the same whatever order the players are listed in.
	using FClaim = ShadowGodsVessels::FBerthClaim;
	TArray<FClaim> Claims = { { 7, TEXT("Vessel_Tern") }, { 3, NAME_None }, { 5, TEXT("Vessel_Albatross") }, { 9, TEXT("Vessel_Petrel") }, { 2, TEXT("Vessel_Skua") }, { 11, TEXT("Vessel_Kittiwake") } };
	const TArray<FName> Expected = { TEXT("Vessel_Skua"), TEXT("Vessel_Albatross"), TEXT("Vessel_Tern"), TEXT("Vessel_Petrel") };
	TestTrue(TEXT("Four owners fill the four berths in PlayerId order; the fifth waits"), ShadowGodsVessels::AssignBerths(Claims, 4) == Expected);
	Algo::Reverse(Claims);
	TestTrue(TEXT("The order players are listed in doesn't matter"), ShadowGodsVessels::AssignBerths(Claims, 4) == Expected);
	const TArray<FName> Two = ShadowGodsVessels::AssignBerths({ { 4, TEXT("Vessel_Tern") }, { 1, NAME_None }, { 3, TEXT("Vessel_Cormorant") } }, 4);
	TestTrue(TEXT("Two owners, two berths taken, two empty"), Two == TArray<FName>({ TEXT("Vessel_Cormorant"), TEXT("Vessel_Tern"), NAME_None, NAME_None }));
	TestEqual(TEXT("Galeport has four berths"), ShadowGodsGaleport::GetPlan().Berths.Num(), 4);

	// What every machine sees: every player's flagship comes from their replicated inventory.
	TArray<FClaim> FromPlayers;
	for (const AShadowGodsPlayerState* Player : { First, Second })
	{
		FromPlayers.Add({ Player->GetPlayerId(), FlagshipOf(Player) });
	}
	const TArray<FName> Berths = ShadowGodsVessels::AssignBerths(FromPlayers, 4);
	TestTrue(TEXT("Both players' flagships are berthed"), Berths.Contains(TEXT("Vessel_Petrel")) && Berths.Contains(TEXT("Vessel_WrensLantern")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsBerthsTest, "ShadowGods.World.BerthsClearThePiers", ShadowGodsGameplayTests::Flags)
bool FShadowGodsBerthsTest::RunTest(const FString& Parameters)
{
	// Each berth: off a pier's side, clear of every deck (rails, cranes and all), of the other
	// berths and of the harbour's own moored ships (but the one it replaces); every class's ship -
	// the procedural stand-in at her full length - fits it unshrunk, over the drop below the cliff's
	// edge and under the patrol frigate circling above.
	using namespace ShadowGodsGaleport;
	using namespace ShadowGodsShipTests;
	const FPlan& Plan = GetPlan();
	const TArray<FShadowGodsSliceArt::FMooredShip> Moored = FShadowGodsSliceArt::GetMooredShips();
	TestEqual(TEXT("Four of the harbour's ships moored at the piers"), Moored.Num(), 4);
	// With the art plugin mounted, the harbour's ships are the kit's (bigger) ships, and the berths
	// hold the classes' kit meshes: both must fit as well.
	const TArray<FShadowGodsSliceArt::FMooredShip> KitMoored = FShadowGodsSliceArt::GetMooredShips(&LoadKit);
	const bool bKit = KitMoored.ContainsByPredicate([](const FShadowGodsSliceArt::FMooredShip& Ship) { return !Ship.Kit.IsEmpty(); });
	if (!bKit)
	{
		AddInfo(TEXT("The art plugin isn't mounted: the kit ships' moorings aren't checked."));
	}
	// The patrol circles 33 m above the summit; her keel is lower than that.
	float PatrolKeel = 2800.f;
	if (const UStaticMesh* Skua = LoadKit(UShadowGodsAirshipComponent::GetKitPath(TEXT("Skua"))))
	{
		PatrolKeel = FMath::Min(PatrolKeel, 3300.f + static_cast<float>(Skua->GetBoundingBox().Min.Z) - 50.f);
	}
	for (const FShadowGodsSliceArt::FMooredShip& Ship : KitMoored)
	{
		if (Ship.Kit.IsEmpty())
		{
			continue;
		}
		const FString Name = FString::Printf(TEXT("The moored %s (%s)"), *Ship.Design.ToString(), *Ship.Kit);
		const FDeck* Deck = Plan.FindDeck(Ship.Deck);
		const FTransform Local = Deck ? Ship.Frame.GetRelativeTransform(GetDeckFrame(*Deck)) : FTransform::Identity;
		const float Near = Ship.Side > 0.f ? static_cast<float>(Local.TransformPosition(FVector(0.f, Ship.Bounds.Min.Y, 0.f)).Y) : -static_cast<float>(Local.TransformPosition(FVector(0.f, Ship.Bounds.Max.Y, 0.f)).Y);
		TestTrue(FString::Printf(TEXT("%s keeps off her pier's rail (%.0f from its edge)"), *Name, Deck ? Near - Deck->HalfWidth : 0.f), Deck && Near >= Deck->HalfWidth + 60.f);
		TestEqual(FString::Printf(TEXT("%s is at her full size"), *Name), static_cast<float>(Ship.Frame.GetScale3D().X), 1.f, 0.001f);
		// Vertex by vertex where her mesh is readable (her box is far bigger than her hull): over the
		// drop, and clear of every deck - piers, slipway and overlooks, cranes and masts and all.
		const UStaticMesh* Mesh = LoadKit(UShadowGodsAirshipComponent::GetKitPath(Ship.Kit));
		const TArray<FVector> Vertices = Mesh ? KitVertices(*Mesh) : TArray<FVector>();
		if (Vertices.Num() == 0)
		{
			AddInfo(FString::Printf(TEXT("%s: her mesh's vertices aren't readable; only her box is checked."), *Name));
		}
		const float OverCliff = Vertices.Num() > 0 ? ClearanceAboveCliff(Ship.Frame, Vertices) : ClearanceAboveCliff(Ship.Frame, Ship.Bounds);
		TestTrue(FString::Printf(TEXT("%s hangs over the drop (keel %.0f above the cliff)"), *Name, OverCliff), OverCliff > 50.f);
		for (const FDeck& Other : Plan.Decks)
		{
			TestEqual(FString::Printf(TEXT("%s keeps clear of %s"), *Name, *Other.Name.ToString()), VerticesOverDeck(Ship.Frame, Vertices, Other, 40.f, 1500.f), 0);
		}
		const float Top = static_cast<float>(Ship.Frame.TransformPosition(FVector(0.f, 0.f, Ship.Bounds.Max.Z)).Z) - ShadowGodsSliceLayout::GaleportHeight;
		TestTrue(FString::Printf(TEXT("%s stays under the patrol's orbit (%.0f above the summit)"), *Name, Top), Top < PatrolKeel);
		for (const FShadowGodsSliceArt::FMooredShip& Other : KitMoored)
		{
			if (&Other != &Ship)
			{
				TestFalse(FString::Printf(TEXT("%s is clear of the moored %s"), *Name, *Other.Design.ToString()),
					Overlap(Footprint(Ship.Frame, FVector2D(Ship.Bounds.Min), FVector2D(Ship.Bounds.Max)), Footprint(Other.Frame, FVector2D(Other.Bounds.Min), FVector2D(Other.Bounds.Max)), 100.f));
			}
		}
	}

	TArray<FQuad> Berths;
	int32 Replaced = 0;
	for (const FBerth& Berth : Plan.Berths)
	{
		const FDeck* Deck = Plan.FindDeck(Berth.Deck);
		if (!TestNotNull(FString::Printf(TEXT("Berth's deck %s"), *Berth.Deck.ToString()), Deck))
		{
			continue;
		}
		const FString Name = FString::Printf(TEXT("Berth %s %+.0f"), *Berth.Deck.ToString(), Berth.Side);
		const FTransform DeckFrame = GetDeckFrame(*Deck);
		const FQuad Box = BerthFootprint(Berth, DeckFrame);
		TestTrue(FString::Printf(TEXT("%s is off a pier"), *Name), Deck->Kind == EDeck::Pier);
		TestTrue(FString::Printf(TEXT("%s keeps off the pier's rail"), *Name), Berth.LateralNear >= Deck->HalfWidth + 60.f);
		for (const FDeck& Other : Plan.Decks)
		{
			TestFalse(FString::Printf(TEXT("%s is clear of %s"), *Name, *Other.Name.ToString()),
				Overlap(Box, Footprint(GetDeckFrame(Other), FVector2D(0.f, -Other.HalfWidth), FVector2D(Other.Length(), Other.HalfWidth)), 40.f));
		}
		for (int32 Index = 0; Index < Berths.Num(); ++Index)
		{
			TestFalse(FString::Printf(TEXT("%s is clear of berth %d"), *Name, Index), Overlap(Box, Berths[Index], 100.f));
		}
		for (const TArray<FShadowGodsSliceArt::FMooredShip>* Ships : { &Moored, &KitMoored })
		{
			for (const FShadowGodsSliceArt::FMooredShip& Ship : *Ships)
			{
				if (Ship.Deck == Berth.Deck && Ship.Side == Berth.Side)
				{
					Replaced += Ships == &Moored ? 1 : 0; // a player's ship takes her place
					continue;
				}
				TestFalse(FString::Printf(TEXT("%s is clear of the moored %s%s"), *Name, *Ship.Design.ToString(), Ship.Kit.IsEmpty() ? TEXT("") : TEXT(" (kit)")),
					Overlap(Box, Footprint(Ship.Frame, FVector2D(Ship.Bounds.Min), FVector2D(Ship.Bounds.Max)), 100.f));
			}
		}
		Berths.Add(Box);

		for (const FShadowGodsVesselInfo& Vessel : ShadowGodsVessels::GetCatalogue())
		{
			const FBox Bounds = FallbackBounds(Vessel);
			const FString Ship = FString::Printf(TEXT("%s at %s"), *Vessel.ItemID.ToString(), *Name);
			TestEqual(FString::Printf(TEXT("%s is about %.1f m long (her pennant streams a little further)"), *Ship, Vessel.LengthMeters), static_cast<float>(Bounds.GetSize().X), Vessel.LengthMeters * 115.f, Vessel.LengthMeters * 15.f);
			// Her stand-in, and her kit mesh when the plugin is mounted: unshrunk, over the drop, and
			// under the patrol's orbit.
			struct FLook { FString Name; FBox Bounds; TArray<FVector> Vertices; };
			TArray<FLook> Looks = { { Ship, Bounds, {} } };
			if (const UStaticMesh* Kit = LoadKit(ShadowGodsVessels::GetKitMeshPath(Vessel)))
			{
				Looks.Add({ Ship + TEXT(" (kit)"), Kit->GetBoundingBox(), KitVertices(*Kit) });
			}
			for (const FLook& Look : Looks)
			{
				const FTransform Placed = PlaceInBerth(Berth, Look.Bounds);
				TestEqual(FString::Printf(TEXT("%s fits unshrunk"), *Look.Name), static_cast<float>(Placed.GetScale3D().X), 1.f, 0.001f);
				const FTransform World = Placed * DeckFrame;
				const float OverCliff = Look.Vertices.Num() > 0 ? ClearanceAboveCliff(World, Look.Vertices) : ClearanceAboveCliff(World, Look.Bounds);
				TestTrue(FString::Printf(TEXT("%s hangs over the drop (keel %.0f above the cliff)"), *Look.Name, OverCliff), OverCliff > 50.f);
				const float Top = static_cast<float>(World.TransformPosition(FVector(0.f, 0.f, Look.Bounds.Max.Z)).Z) - ShadowGodsSliceLayout::GaleportHeight;
				TestTrue(FString::Printf(TEXT("%s stays under the patrol's orbit (%.0f above the summit)"), *Look.Name, Top), Top < PatrolKeel);
			}
		}
	}
	TestEqual(TEXT("One berth takes a moored ship's place"), Replaced, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsAirshipRotorsTest, "ShadowGods.World.KitAirshipsHaveTheirScrews", ShadowGodsGameplayTests::Flags)
bool FShadowGodsAirshipRotorsTest::RunTest(const FString& Parameters)
{
	// Every kit ship (with the art plugin mounted) carries her class's screws on "prop_" sockets, each
	// socket's rotor exists, and the port and starboard screws pair up mirror-wise and turn opposite ways.
	using namespace ShadowGodsShipTests;
	struct FKit { const TCHAR* Name; int32 Screws; };
	const FKit Kits[] = {
		{ TEXT("Petrel"), 1 }, { TEXT("Tern"), 2 }, { TEXT("Tern_WrensLantern"), 2 }, { TEXT("Kittiwake"), 3 }, { TEXT("Cormorant"), 2 },
		{ TEXT("Cormorant_TraderCrimson"), 2 }, { TEXT("Skua"), 4 }, { TEXT("Skua_Pirate"), 4 }, { TEXT("Albatross"), 6 },
	};
	if (!LoadKit(UShadowGodsAirshipComponent::GetKitPath(TEXT("Tern"))))
	{
		AddInfo(TEXT("The art plugin isn't mounted: the kit ships aren't checked."));
		return true;
	}
	for (const FKit& Kit : Kits)
	{
		const UStaticMesh* Hull = LoadKit(UShadowGodsAirshipComponent::GetKitPath(Kit.Name));
		if (!TestNotNull(FString::Printf(TEXT("SM_Airship_%s"), Kit.Name), Hull))
		{
			continue;
		}
		const FString Class = UShadowGodsAirshipComponent::GetClassName(*Hull);
		TMap<FString, FVector> Screws;
		for (const UStaticMeshSocket* Socket : Hull->Sockets)
		{
			const FString Name = Socket ? Socket->SocketName.ToString() : FString();
			if (Name.StartsWith(TEXT("prop_")))
			{
				Screws.Add(Name, Socket->RelativeLocation);
				TestNotNull(FString::Printf(TEXT("%s's %s has its rotor"), Kit.Name, *Name), LoadKit(UShadowGodsAirshipComponent::GetRotorPath(Class, Name)));
			}
		}
		TestEqual(FString::Printf(TEXT("%s's screws"), Kit.Name), Screws.Num(), Kit.Screws);
		for (const TPair<FString, FVector>& Screw : Screws)
		{
			if (Screw.Key.StartsWith(TEXT("prop_R")))
			{
				const FString Port = Screw.Key.Replace(TEXT("prop_R"), TEXT("prop_L"));
				const FVector* Mirror = Screws.Find(Port);
				TestTrue(FString::Printf(TEXT("%s's %s has its port twin"), Kit.Name, *Screw.Key), Mirror && Mirror->Equals(Screw.Value * FVector(1.f, -1.f, 1.f), 1.f));
				TestEqual(FString::Printf(TEXT("%s's %s turns the other way from %s"), Kit.Name, *Port, *Screw.Key),
					UShadowGodsAirshipComponent::GetRotorDirection(Port), -UShadowGodsAirshipComponent::GetRotorDirection(Screw.Key));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsVoyageTest, "ShadowGods.World.VoyagesNeedAShipAChartAndTheKeeper", ShadowGodsGameplayTests::Flags)
bool FShadowGodsVoyageTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsSliceLayout;
	FShadowGodsTestWorld TestWorld;
	UShadowGodsVoyageSubsystem* Voyages = UShadowGodsVoyageSubsystem::Get(TestWorld.World);
	const UShadowGodsSliceWorldSubsystem* Slice = TestWorld.World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(TestWorld.World);
	if (!TestNotNull(TEXT("Voyage subsystem"), Voyages) || !TestNotNull(TEXT("Slice subsystem"), Slice) || !Data)
	{
		return false;
	}
	TestEqual(TEXT("Four moorings"), UShadowGodsVoyageSubsystem::GetMoorings().Num(), 4);
	for (const FShadowGodsMooring& Mooring : UShadowGodsVoyageSubsystem::GetMoorings())
	{
		FVector Landing;
		TestTrue(FString::Printf(TEXT("%s has a landing"), *Mooring.Name), Slice->GetPointOfInterest(Mooring.LandingID, Landing));
	}

	// Hob's ferry, as the slice places him; a dockhand at the Duskwatch mast.
	auto SpawnKeeper = [&TestWorld](const FMooringMast& Mast, EShadowGodsNpcRole Role, FName Mooring)
	{
		const FVector2D Spot = Mast.KeeperSpot();
		AShadowGodsNPCActor* Keeper = TestWorld.Spawn<AShadowGodsNPCActor>(FVector(Spot, GetGroundHeight(Spot) + 100.f), FRotator(0.f, Mast.FrontYaw(), 0.f));
		Keeper->NpcRole = Role;
		Keeper->MooringID = Mooring;
		return Keeper;
	};
	AShadowGodsNPCActor* Hob = SpawnKeeper(GetFerryMast(), EShadowGodsNpcRole::Ferry, UShadowGodsSliceWorldSubsystem::POI_FerryVale);
	Hob->FerryDestinationID = UShadowGodsSliceWorldSubsystem::POI_GaleportFerry;
	Hob->FerryArrivalYaw = UShadowGodsVoyageSubsystem::FindMooring(UShadowGodsSliceWorldSubsystem::POI_GaleportFerry)->ArrivalYaw;
	AShadowGodsNPCActor* Rook = SpawnKeeper(GetDuskwatchMast(), EShadowGodsNpcRole::Dockhand, UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast);
	AShadowGodsPlayerCharacter* Pawn = TestWorld.Spawn<AShadowGodsPlayerCharacter>(Hob->GetActorLocation() + Hob->GetActorForwardVector() * 150.f);
	AShadowGodsPlayerState* Player = TestWorld.Spawn<AShadowGodsPlayerState>();
	if (!Pawn || !Player)
	{
		return false;
	}
	Pawn->SetPlayerState(Player);
	auto Place = [Pawn](const AActor* Keeper) { Pawn->SetActorLocation(Keeper->GetActorLocation() + Keeper->GetActorForwardVector() * 150.f); };
	auto At = [Pawn, Slice](FName PointID)
	{
		FVector Location;
		return Slice->GetPointOfInterest(PointID, Location) && FVector::Dist2D(Pawn->GetActorLocation(), Location) < 100.f;
	};
	auto Options = [Player, Data](const AShadowGodsNPCActor* Keeper) { return UShadowGodsVoyageSubsystem::GetOptions(Player, Keeper, Data->GetItems()); };

	// No ship: Hob's ferry works exactly as before, and charts both ends.
	TestEqual(TEXT("Without a ship, Hob offers only the ferry"), Options(Hob).Num(), 1);
	IShadowGodsInteractable::Execute_OnInteract(Hob, Pawn);
	TestTrue(TEXT("Talking to Hob without a ship takes the ferry up to Galeport"), At(UShadowGodsSliceWorldSubsystem::POI_GaleportFerry));
	TestTrue(TEXT("Talking to Hob charts his mast"), Player->DiscoveredMoorings.Contains(UShadowGodsSliceWorldSubsystem::POI_FerryVale));
	TestTrue(TEXT("Arriving charts the Grand Pier"), Player->DiscoveredMoorings.Contains(UShadowGodsSliceWorldSubsystem::POI_GaleportFerry));

	// A dockhand tells a player with no ship that they need one; talking charts his mast.
	Place(Rook);
	TArray<FString> Lines;
	Voyages->HandleKeeperTalk(*Rook, *Pawn, Lines);
	TestTrue(TEXT("The dockhand says you need a ship"), Lines.Num() == 1 && Lines[0].Contains(TEXT("hulls of their own")));
	TestTrue(TEXT("Talking to the dockhand charts the Duskwatch mast"), Player->DiscoveredMoorings.Contains(UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast));
	TestEqual(TEXT("The dockhand runs no ferry"), Options(Rook).Num(), 0);
	TestFalse(TEXT("No sailing without a ship"), Voyages->RequestVoyage(Pawn, Rook, UShadowGodsSliceWorldSubsystem::POI_FerryVale, false));
	TestTrue(TEXT("...and nobody moves"), FVector::Dist2D(Pawn->GetActorLocation(), Rook->GetActorLocation()) < 300.f);

	// With a ship: Hob's menu has the ferry, then the ship to every other charted mooring.
	Player->InventoryComponent->AddItem(TEXT("Vessel_Tern"), 1);
	Place(Hob);
	const TArray<FShadowGodsVoyageOption> AtHob = Options(Hob);
	TestEqual(TEXT("Hob: the ferry, the Grand Pier and the Duskwatch mast"), AtHob.Num(), 3);
	TestTrue(TEXT("The ferry comes first"), AtHob.Num() > 0 && AtHob[0].bFerry && AtHob[0].DestinationID == UShadowGodsSliceWorldSubsystem::POI_GaleportFerry);
	TestTrue(TEXT("The ship is named"), AtHob.Num() > 1 && AtHob[1].Label.Contains(TEXT("Tern-class Courier Cutter")));
	TestFalse(TEXT("The Ashgrave mast isn't charted"), AtHob.ContainsByPredicate([](const FShadowGodsVoyageOption& Option) { return Option.DestinationID == UShadowGodsSliceWorldSubsystem::POI_AshgraveMast; }));
	IShadowGodsInteractable::Execute_OnInteract(Hob, Pawn);
	TestTrue(TEXT("A ship owner talking to Hob gets the menu, not the ferry"), FVector::Dist2D(Pawn->GetActorLocation(), Hob->GetActorLocation()) < 300.f);

	TestFalse(TEXT("No voyage to an uncharted mooring"), Voyages->RequestVoyage(Pawn, Hob, UShadowGodsSliceWorldSubsystem::POI_AshgraveMast, false));
	TestFalse(TEXT("No voyage to where you stand"), Voyages->RequestVoyage(Pawn, Hob, UShadowGodsSliceWorldSubsystem::POI_FerryVale, false));
	Place(Rook);
	TestFalse(TEXT("No ferry from a dockhand's mast"), Voyages->RequestVoyage(Pawn, Rook, UShadowGodsSliceWorldSubsystem::POI_FerryVale, true));
	Pawn->SetActorLocation(Hob->GetActorLocation() + FVector(1000.f, 0.f, 0.f));
	TestFalse(TEXT("No voyage from out of the keeper's reach"), Voyages->RequestVoyage(Pawn, Hob, UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast, false));
	Place(Hob);
	TestTrue(TEXT("Sail the Tern from Hob's mast to Duskwatch"), Voyages->RequestVoyage(Pawn, Hob, UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast, false));
	TestTrue(TEXT("...and step off at the Duskwatch mast"), At(UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast));
	TestEqual(TEXT("...facing the road"), static_cast<float>(FRotator::NormalizeAxis(Pawn->GetActorRotation().Yaw)), static_cast<float>(FRotator::NormalizeAxis(GetDuskwatchMast().FrontYaw())), 1.f);

	// Walking up to a mooring charts it too.
	FVector Ashgrave;
	Slice->GetPointOfInterest(UShadowGodsSliceWorldSubsystem::POI_AshgraveMast, Ashgrave);
	Pawn->SetActorLocation(Ashgrave + FVector(600.f, 0.f, 0.f));
	Voyages->TickDiscovery();
	TestTrue(TEXT("Walking up to the Ashgrave mast charts it"), Player->DiscoveredMoorings.Contains(UShadowGodsSliceWorldSubsystem::POI_AshgraveMast));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsMastRouteTest, "ShadowGods.World.FallbackRoutesRoundTheMasts", ShadowGodsGameplayTests::Flags)
bool FShadowGodsMastRouteTest::RunTest(const FString& Parameters)
{
	// Routes to and from the Vale's moorings, and between the Vale's places, never walk into a
	// mooring mast; walking them with replanning arrives.
	using namespace ShadowGodsSliceLayout;
	FShadowGodsTestWorld TestWorld(true);
	const UShadowGodsSliceWorldSubsystem* Slice = TestWorld.World->GetSubsystem<UShadowGodsSliceWorldSubsystem>();
	if (!TestNotNull(TEXT("Slice subsystem"), Slice) || !TestTrue(TEXT("Slice is active"), Slice->IsSliceActive()))
	{
		return false;
	}
	const FName Places[] = {
		UShadowGodsSliceWorldSubsystem::POI_FerryVale, UShadowGodsSliceWorldSubsystem::POI_DuskwatchMast, UShadowGodsSliceWorldSubsystem::POI_AshgraveMast,
		UShadowGodsSliceWorldSubsystem::POI_PlayerStart, UShadowGodsSliceWorldSubsystem::POI_Herald, UShadowGodsSliceWorldSubsystem::POI_SunkenField,
		UShadowGodsSliceWorldSubsystem::POI_Thornhollow, UShadowGodsSliceWorldSubsystem::POI_ThornhollowClearing, UShadowGodsSliceWorldSubsystem::POI_Duskwatch,
		UShadowGodsSliceWorldSubsystem::POI_DuskwatchTop, UShadowGodsSliceWorldSubsystem::POI_AshgraveEntrance, UShadowGodsSliceWorldSubsystem::POI_AshgraveHall,
	};
	// Starts on the Vale's floor (the walk below keeps its height, so not up on Duskwatch's platform).
	TArray<FVector> Starts;
	for (const FName& Place : Places)
	{
		FVector Location;
		if (TestTrue(FString::Printf(TEXT("%s exists"), *Place.ToString()), Slice->GetPointOfInterest(Place, Location)) && Place != UShadowGodsSliceWorldSubsystem::POI_DuskwatchTop)
		{
			Starts.Add(Location);
		}
	}
	for (const FMooringMast& Mast : GetMooringMasts())
	{
		Starts.Add(FVector(Mast.KeeperSpot(), GetGroundHeight(Mast.KeeperSpot()) + 100.f));
	}

	const TArray<FMooringMast> Masts = GetMooringMasts();
	auto ClearOfMasts = [&Masts](const FVector& A, const FVector& B)
	{
		for (const FMooringMast& Mast : Masts)
		{
			if (DistanceToSegment(Mast.Center, FVector2D(A), FVector2D(B)) < MooringMastRadius + 40.f)
			{
				return false;
			}
		}
		return true;
	};
	int32 Legs = 0;
	for (const FVector& Start : Starts)
	{
		for (const FName& Goal : Places)
		{
			TArray<FVector> Route;
			Slice->GetRoute(Start, Goal, Route);
			FVector Previous = Start;
			for (const FVector& Point : Route)
			{
				++Legs;
				if (!ClearOfMasts(Previous, Point))
				{
					AddError(FString::Printf(TEXT("Route from %s to %s: leg %s -> %s walks into a mooring mast"), *Start.ToCompactString(), *Goal.ToString(), *Previous.ToCompactString(), *Point.ToCompactString()));
				}
				Previous = Point;
			}

			// Replanning every couple of seconds from wherever the agent has got to arrives.
			FVector GoalLocation;
			Slice->GetPointOfInterest(Goal, GoalLocation);
			FVector Position = Start;
			bool bArrived = false;
			for (int32 Step = 0; Step < 1200 && !bArrived; ++Step)
			{
				Slice->GetRoute(Position, Goal, Route);
				int32 Index = 0;
				while (Index < Route.Num() - 1 && FVector::Dist2D(Position, Route[Index]) < 120.f)
				{
					++Index;
				}
				if (Route.Num() == 0)
				{
					break;
				}
				const FVector Before = Position;
				for (int32 Stride = 0; Stride < 12 && Index < Route.Num(); ++Stride)
				{
					const FVector ToNext = (Route[Index] - Position) * FVector(1.f, 1.f, 0.f);
					if (ToNext.Size() <= 60.f)
					{
						Position = FVector(Route[Index].X, Route[Index].Y, Position.Z);
						++Index;
					}
					else
					{
						Position += ToNext.GetSafeNormal() * 60.f;
					}
				}
				if (!ClearOfMasts(Before, Position))
				{
					AddError(FString::Printf(TEXT("Replanning from %s to %s walks into a mooring mast near %s"), *Start.ToCompactString(), *Goal.ToString(), *Position.ToCompactString()));
					break;
				}
				bArrived = FVector::Dist2D(Position, GoalLocation) < 200.f;
			}
			TestTrue(FString::Printf(TEXT("Replanning from %s reaches %s (ended at %s)"), *Start.ToCompactString(), *Goal.ToString(), *Position.ToCompactString()), bArrived);
		}
	}
	TestTrue(TEXT("Some legs were checked"), Legs > 100);

	// The masts stand on the Vale floor, clear of Greyspire's slopes.
	for (const FMooringMast& Mast : Masts)
	{
		TestTrue(FString::Printf(TEXT("The mast at %s stands in the Vale"), *Mast.Center.ToString()), GetGreyspireHeight(Mast.Center) <= GetValeGroundHeight(Mast.Center));
	}
	return true;
}

#endif
