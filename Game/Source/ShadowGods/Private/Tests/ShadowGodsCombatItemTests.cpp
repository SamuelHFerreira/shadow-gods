#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/ShadowGodsTestWorld.h"
#include "Abilities/ShadowGodsCoreAttributeSet.h"
#include "Abilities/ShadowGodsNativeAbilities.h"
#include "Abilities/ShadowGodsNativeEffects.h"
#include "AI/ShadowGodsAIControllerBase.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "AI/Enemies/ShadowGodsEnemy_Galeport.h"
#include "AI/Enemies/ShadowGodsEnemy_Undead.h"
#include "Art/ShadowGodsCharacterLook.h"
#include "Art/ShadowGodsGearKit.h"
#include "Characters/ShadowGodsPlayerCharacter.h"
#include "Core/ShadowGodsGameState.h"
#include "Core/ShadowGodsPlayerState.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Items/ShadowGodsInventoryComponent.h"
#include "Items/ShadowGodsItemEffects.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsVendorComponent.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "AbilitySystemComponent.h"
#include "Engine/DataTable.h"
#include "UObject/UObjectIterator.h"
#include "ShadowGodsGameplayTags.h"

namespace ShadowGodsCombatItemTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** One hit from Source to Target exactly as an attack ability would (as in ShadowGods.Combat.*). */
	void Hit(AShadowGodsCharacterBase* Source, AShadowGodsCharacterBase* Target, float BaseDamage)
	{
		UAbilitySystemComponent* SourceASC = Source->GetAbilitySystemComponent();
		FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
		Context.AddSourceObject(Source);
		FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(UGE_ShadowGodsDamage::StaticClass(), 1, Context);
		Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Base, BaseDamage);
		Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_PoiseBase, 0.f);
		Spec.Data->SetSetByCallerMagnitude(ShadowGodsGameplayTags::Data_Damage_Multiplier, 1.f);
		SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Target->GetAbilitySystemComponent());
	}

	/** A created character with its player state, as the game mode and the inventory need. */
	struct FHero
	{
		AShadowGodsPlayerCharacter* Pawn = nullptr;
		AShadowGodsPlayerState* PlayerState = nullptr;

		FHero(FShadowGodsTestWorld& TestWorld, FName ClassID = TEXT("Class_Warrior"))
		{
			UShadowGodsProgressionSubsystem* Progression = TestWorld.GameInstance->GetSubsystem<UShadowGodsProgressionSubsystem>();
			Pawn = TestWorld.Spawn<AShadowGodsPlayerCharacter>(FVector(0.f, 0.f, 100.f));
			PlayerState = TestWorld.Spawn<AShadowGodsPlayerState>();
			if (!Progression || !Pawn || !PlayerState)
			{
				Pawn = nullptr;
				return;
			}
			Pawn->SetPlayerState(PlayerState);
			Progression->InitializeCharacter(PlayerState, Pawn, TEXT("Race_Human"), ClassID);
			// What possession hooks up in a session: every inventory change refreshes the equipment.
			PlayerState->InventoryComponent->OnInventoryChanged.AddUObject(Pawn, &AShadowGodsPlayerCharacter::RefreshEquipment);
		}

		bool IsValid() const { return Pawn && PlayerState && PlayerState->bCharacterInitialized; }

		float Get(const FGameplayAttribute& Attribute) const { return Pawn->GetAbilitySystemComponent()->GetNumericAttribute(Attribute); }
	};

	/**
	 * Moves the world's clock and timers forward (effect durations and periods, ability delays)
	 * without ticking actors. GAS checks an effect's expiry against the world time, so both move.
	 */
	void Advance(UWorld* World, float Seconds)
	{
		constexpr float Step = 0.25f;
		for (float Elapsed = 0.f; Elapsed < Seconds - KINDA_SMALL_NUMBER; Elapsed += Step)
		{
			++GFrameCounter; // the timer manager ticks once per frame
			World->TimeSeconds += Step;
			World->GetTimerManager().Tick(Step);
		}
	}

	/**
	 * Adds a test-only row to this test world's own items table (built from the CSV for its game
	 * instance) and removes it when the test ends.
	 */
	struct FScopedItemRow
	{
		UDataTable* Table = nullptr;
		FName RowName;

		FScopedItemRow(FShadowGodsTestWorld& TestWorld, const FST_ItemDefinition& Item)
			: RowName(Item.ItemID)
		{
			const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(TestWorld.World);
			Table = Data ? Data->GetItems() : nullptr;
			if (Table)
			{
				Table->AddRow(RowName, Item);
			}
		}

		~FScopedItemRow()
		{
			if (Table)
			{
				Table->RemoveRow(RowName);
			}
		}
	};

	FST_ItemDefinition MakeItem(const TCHAR* ItemID, EShadowGodsItemType Type, EShadowGodsEquipSlot Slot, int32 BaseValue)
	{
		FST_ItemDefinition Item;
		Item.ItemID = ItemID;
		Item.DisplayName = FText::FromString(ItemID);
		Item.ItemType = Type;
		Item.EquipSlot = Slot;
		Item.BaseValue = BaseValue;
		return Item;
	}

	/** Every look dressed before the registry existed: the classes, Valcrest's enemies and its NPCs' ArtLooks. */
	const TCHAR* const ExistingArchetypes[] = {
		TEXT("Class_Warrior"), TEXT("Class_Cleric"), TEXT("Class_Sorcerer"), TEXT("Class_Rogue"), TEXT("Class_Sailor"), TEXT("Class_Captain"),
		TEXT("Enemy_Undead_Wight"), TEXT("Enemy_Beastkin_Alpha"), TEXT("Enemy_Cultist_Warlock"), TEXT("Enemy_Barrow_Warden"),
		TEXT("Enemy_SkyPirate"), TEXT("Enemy_PirateGunner"), TEXT("Enemy_Smuggler"), TEXT("Enemy_AetherWraith"), TEXT("Enemy_Duelist"),
		TEXT("Enemy_PirateLord"),
		TEXT("Npc_Herald"), TEXT("Npc_Trader"), TEXT("Npc_Ferryman"), TEXT("Npc_Ferrywoman"), TEXT("Npc_Mayor"), TEXT("Npc_Harbormaster"),
		TEXT("Npc_Commodore"), TEXT("Npc_Alchemist"), TEXT("Npc_Shipwright"), TEXT("Npc_Shipbroker"), TEXT("Npc_Dockhand"),
		TEXT("Npc_Chandler"), TEXT("Npc_Lamplighter"), TEXT("Npc_Cartographer"), TEXT("Npc_Innkeeper"), TEXT("Npc_Tollwarden"),
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsLookRegistryTest, "ShadowGods.Art.LookRegistryResolves", ShadowGodsCombatItemTests::Flags)
bool FShadowGodsLookRegistryTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsCharacterArt;

	for (const FString& Duplicate : ShadowGodsLooks::GetDuplicateRegistrations())
	{
		AddError(FString::Printf(TEXT("Look registered more than once: %s"), *Duplicate));
	}

	// Everything the game dresses: the old list, every class row, every enemy class and every
	// gear-kit look.
	TArray<FName> Wanted;
	for (const TCHAR* Archetype : ShadowGodsCombatItemTests::ExistingArchetypes)
	{
		Wanted.AddUnique(Archetype);
	}
	if (const UDataTable* Classes = UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct()))
	{
		for (const TPair<FName, uint8*>& Row : Classes->GetRowMap())
		{
			Wanted.AddUnique(reinterpret_cast<const FST_ClassDefinition*>(Row.Value)->ClassID);
		}
	}
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (It->IsChildOf(AShadowGodsEnemyCharacterBase::StaticClass()) && !It->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)
			&& !It->GetName().StartsWith(TEXT("SKEL_")) && !It->GetName().StartsWith(TEXT("REINST_")))
		{
			Wanted.AddUnique(It->GetDefaultObject<AShadowGodsEnemyCharacterBase>()->GetArtArchetype());
		}
	}
	for (const ShadowGodsGearKit::FGearLook& Kit : ShadowGodsGearKit::AllLooks())
	{
		Wanted.AddUnique(Kit.Archetype);
	}

	const TArray<FName> Registered = ShadowGodsLooks::GetRegisteredArchetypes();
	for (const FName& Archetype : Wanted)
	{
		const FString Id = Archetype.ToString();
		if (!TestNotNull(FString::Printf(TEXT("%s has a registered look"), *Id), ShadowGodsLooks::Find(Archetype)))
		{
			continue;
		}
		TestFalse(FString::Printf(TEXT("%s: the registering file is known"), *Id), ShadowGodsLooks::GetSource(Archetype).IsEmpty());
		// Today's looks dress in their own gear-kit look, when the kit has one.
		const FName Kit = ShadowGodsLooks::GetKitArchetype(Archetype);
		if (ShadowGodsGearKit::FindLook(Archetype))
		{
			TestEqual(FString::Printf(TEXT("%s dresses in its own kit look"), *Id), Kit, Archetype);
		}
		else if (Kit != Archetype)
		{
			TestNotNull(FString::Printf(TEXT("%s's KitLook %s is in the gear kit"), *Id, *Kit.ToString()), ShadowGodsGearKit::FindLook(Kit));
		}
	}
	TestTrue(TEXT("Every registered archetype was found"), Registered.Num() >= static_cast<int32>(UE_ARRAY_COUNT(ShadowGodsCombatItemTests::ExistingArchetypes)));

	// A few looks as they were before the registry.
	if (const FLook* Warrior = ShadowGodsLooks::Find(TEXT("Class_Warrior")))
	{
		TestTrue(TEXT("Warrior: sword, kite shield, great helm"), Warrior->Main == EMain::Sword && Warrior->Off == EOff::KiteShield && Warrior->Head == EHead::GreatHelm);
		TestEqual(TEXT("Warrior: crimson cloak"), Warrior->Cloak, FName(TEXT("Cloth_Rough:Crimson")));
	}
	const FLook Ferryman = ShadowGodsLooks::Resolve(TEXT("Npc_Ferryman"), NAME_None);
	const FLook Ferrywoman = ShadowGodsLooks::Resolve(TEXT("Npc_Ferrywoman"), NAME_None);
	TestTrue(TEXT("The ferry keepers share a look on two figures"), !Ferryman.bFemale && Ferrywoman.bFemale && Ferryman.Head == EHead::Goggles && Ferrywoman.Head == EHead::Goggles);
	TestTrue(TEXT("Barrow Warden: great blade, horned helm"), ShadowGodsLooks::Resolve(TEXT("Enemy_Barrow_Warden"), NAME_None).Main == EMain::GreatBlade
		&& ShadowGodsLooks::Resolve(TEXT("Enemy_Barrow_Warden"), NAME_None).Head == EHead::HornedHelm);

	// Races scale the archetype's body.
	const FVector Rogue = ShadowGodsLooks::Resolve(TEXT("Class_Rogue"), NAME_None).Scale;
	TestEqual(TEXT("Human keeps the archetype's scale"), ShadowGodsLooks::Resolve(TEXT("Class_Rogue"), TEXT("Race_Human")).Scale, Rogue);
	TestEqual(TEXT("Dwarf: broad and short"), ShadowGodsLooks::Resolve(TEXT("Class_Rogue"), TEXT("Race_Dwarf")).Scale, Rogue * FVector(1.12f, 1.12f, 0.82f));
	TestEqual(TEXT("Halfling: small"), ShadowGodsLooks::Resolve(TEXT("Class_Rogue"), TEXT("Race_Halfling")).Scale, Rogue * 0.74f);
	TestEqual(TEXT("Elf: slender and tall"), ShadowGodsLooks::Resolve(TEXT("Class_Rogue"), TEXT("Race_Elf")).Scale, Rogue * FVector(0.97f, 0.97f, 1.05f));
	TestEqual(TEXT("Wight keeps its own proportions"), ShadowGodsLooks::Resolve(TEXT("Enemy_Undead_Wight"), NAME_None).Scale, FVector(0.95f, 0.95f, 1.02f));

	// Nobody registered it: the default look, dressed in its own (missing) kit look.
	TestNull(TEXT("Unknown archetype is not registered"), ShadowGodsLooks::Find(TEXT("Npc_NobodyAtAll")));
	const FLook Unknown = ShadowGodsLooks::Resolve(TEXT("Npc_NobodyAtAll"), NAME_None);
	const FLook Default = FLook();
	TestTrue(TEXT("Unknown archetype gets the default look"), Unknown.Body == Default.Body && Unknown.Main == EMain::None && Unknown.Head == EHead::None && Unknown.Scale == FVector(1.f));
	TestEqual(TEXT("Unknown archetype keeps its own kit name"), ShadowGodsLooks::GetKitArchetype(TEXT("Npc_NobodyAtAll")), FName(TEXT("Npc_NobodyAtAll")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsYieldTest, "ShadowGods.Combat.YieldStopsAndCredits", ShadowGodsCombatItemTests::Flags)
bool FShadowGodsYieldTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsCombatItemTests;
	FShadowGodsTestWorld TestWorld;
	FHero Hero(TestWorld);
	AShadowGodsEnemy_Duelist* Duelist = TestWorld.Spawn<AShadowGodsEnemy_Duelist>(FVector(200.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f));
	AShadowGodsEnemy_Undead* Wight = TestWorld.Spawn<AShadowGodsEnemy_Undead>(FVector(0.f, 600.f, 100.f));
	AShadowGodsAIControllerBase* AI = Duelist ? Cast<AShadowGodsAIControllerBase>(Duelist->GetController()) : nullptr;
	if (!Hero.IsValid() || !Duelist || !Wight || !TestNotNull(TEXT("The duelist has its AI"), AI))
	{
		AddError(TEXT("Test world setup failed"));
		return false;
	}
	AShadowGodsPlayerCharacter* Player = Hero.Pawn;
	AShadowGodsPlayerState* PlayerState = Hero.PlayerState;

	// A duel to the yield at 60%, like Arkhmuth's.
	Duelist->YieldHealthFraction = 0.6f;
	Duelist->YieldLine = FText::FromString(TEXT("Enough. You have teeth."));
	AI->EngageTarget(Player);
	TestTrue(TEXT("The duelist fights the player"), AI->GetCurrentTarget() == Player);
	const float MaxHealth = Duelist->GetMaxHealth();
	const int32 Experience = PlayerState->Experience;
	const int32 Gold = PlayerState->Currency;

	Hit(Player, Duelist, 10.f);
	TestFalse(TEXT("A hit above the threshold: still fighting"), Duelist->IsYielded());
	TestTrue(TEXT("...and hurt"), Duelist->GetHealth() < MaxHealth && Duelist->GetHealth() > MaxHealth * 0.6f);

	// A blow past the threshold, even a lethal one, stops at it.
	Hit(Player, Duelist, 5000.f);
	TestTrue(TEXT("Yields"), Duelist->IsYielded());
	TestFalse(TEXT("Yielding is not dying"), Duelist->IsDead());
	TestEqual(TEXT("Health held at the threshold"), Duelist->GetHealth(), MaxHealth * 0.6f, 0.01f);
	TestFalse(TEXT("The player no longer counts it as hostile"), Player->IsHostileTo(Duelist));
	TestFalse(TEXT("It no longer counts the player as hostile"), Duelist->IsHostileTo(Player));
	TestEqual(TEXT("Neutral now"), Duelist->GetTeam(), EShadowGodsTeam::Neutral);
	TestNull(TEXT("Its AI dropped the player"), AI->GetCurrentTarget());
	TestEqual(TEXT("...and walks home"), AI->GetBrainState(), EShadowGodsAIState::ReturningHome);
	TestFalse(TEXT("No attack still winding up"), Duelist->IsWindingUpAttack());

	// Credited through the game mode's kill path: experience, gold and the quests' kill credit.
	const int32 Earned = PlayerState->Experience - Experience;
	TestTrue(TEXT("Experience for the defeat"), Earned > 0);
	TestEqual(TEXT("Gold for the defeat"), PlayerState->Currency - Gold, Duelist->CurrencyReward);
	TestEqual(TEXT("Counted as a kill"), PlayerState->EnemiesKilled, 1);
	TestTrue(TEXT("KillEnemyType credit"), PlayerState->KillCredits.Contains(Duelist->EnemyID));

	// Out of the fight for good: no more damage, no second credit, and a reset leaves it be.
	Hit(Player, Duelist, 50.f);
	TestEqual(TEXT("A yielded enemy takes no damage"), Duelist->GetHealth(), MaxHealth * 0.6f, 0.01f);
	TestEqual(TEXT("...and is credited once"), PlayerState->Experience - Experience, Earned);
	Duelist->ResetEncounterState();
	TestTrue(TEXT("A player's death doesn't bring it back to the fight"), Duelist->IsYielded() && FMath::IsNearlyEqual(Duelist->GetHealth(), MaxHealth * 0.6f, 0.01f));
	AI->EngageTarget(Player);
	TestNull(TEXT("It can't be drawn back in"), AI->GetCurrentTarget());

	// An enemy without a yield fraction still dies.
	Hit(Player, Wight, 5000.f);
	TestTrue(TEXT("No yield fraction: a lethal blow kills"), Wight->IsDead() && !Wight->IsYielded());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsEquipStatsTest, "ShadowGods.Items.GenericEquipStatsApply", ShadowGodsCombatItemTests::Flags)
bool FShadowGodsEquipStatsTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsCombatItemTests;
	using UAttrs = UShadowGodsCoreAttributeSet;

	// The parser takes the attribute set's spelling and nothing else.
	TMap<FName, float> Stats;
	FString Error;
	TestTrue(TEXT("Parses stats, spaces allowed"), ShadowGodsItemEffects::ParseStats(TEXT(" AttackPower=6; Defense = -1 ;"), ShadowGodsItemEffects::GetStatNames(), Stats, &Error)
		&& Stats.Num() == 2 && Stats.FindRef(TEXT("AttackPower")) == 6.f && Stats.FindRef(TEXT("Defense")) == -1.f);
	TestTrue(TEXT("Empty text is no stats"), ShadowGodsItemEffects::ParseStats(FString(), ShadowGodsItemEffects::GetStatNames(), Stats, &Error) && Stats.Num() == 0);
	TestFalse(TEXT("A misspelt stat is rejected"), ShadowGodsItemEffects::ParseStats(TEXT("AttackPowr=6"), ShadowGodsItemEffects::GetStatNames(), Stats, &Error));
	TestTrue(TEXT("...with nothing half-applied"), Stats.Num() == 0 && Error.Contains(TEXT("AttackPowr")));
	TestFalse(TEXT("Stats are case-sensitive"), ShadowGodsItemEffects::ParseStats(TEXT("attackpower=6"), ShadowGodsItemEffects::GetStatNames(), Stats));
	TestFalse(TEXT("A stat given twice is rejected"), ShadowGodsItemEffects::ParseStats(TEXT("Defense=1;Defense=2"), ShadowGodsItemEffects::GetStatNames(), Stats));
	TestFalse(TEXT("A value must be a number"), ShadowGodsItemEffects::ParseStats(TEXT("Defense=high"), ShadowGodsItemEffects::GetStatNames(), Stats));
	TestFalse(TEXT("A pair needs its '='"), ShadowGodsItemEffects::ParseStats(TEXT("Defense"), ShadowGodsItemEffects::GetStatNames(), Stats));

	FShadowGodsTestWorld TestWorld;
	FHero Hero(TestWorld);
	if (!Hero.IsValid())
	{
		AddError(TEXT("Test world setup failed"));
		return false;
	}
	UShadowGodsInventoryComponent* Inventory = Hero.PlayerState->InventoryComponent;

	// A data-only accessory: no native effect class, only EquipStats.
	FST_ItemDefinition Charm = MakeItem(TEXT("Item_TestStatCharm"), EShadowGodsItemType::Armor, EShadowGodsEquipSlot::Accessory, 999);
	Charm.EquipStats = TEXT("AttackPower=6;Defense=1;MaxPoise=10");
	// A body armour with both: a native EquipEffect (leather, +2 Defense) and EquipStats.
	FST_ItemDefinition Coat = MakeItem(TEXT("Item_TestStatCoat"), EShadowGodsItemType::Armor, EShadowGodsEquipSlot::Body, 999);
	Coat.EquipEffect = UGE_Item_LeatherArmor::StaticClass();
	Coat.EquipStats = TEXT("MaxHealth=15");
	FScopedItemRow CharmRow(TestWorld, Charm);
	FScopedItemRow CoatRow(TestWorld, Coat);
	TestTrue(TEXT("The test items are valid rows"), ShadowGodsItemEffects::ValidateItem(Charm, Error) && ShadowGodsItemEffects::ValidateItem(Coat, Error));

	const float AttackPower = Hero.Get(UAttrs::GetAttackPowerAttribute());
	const float Defense = Hero.Get(UAttrs::GetDefenseAttribute());
	const float MaxPoise = Hero.Get(UAttrs::GetMaxPoiseAttribute());
	const float MaxHealth = Hero.Get(UAttrs::GetMaxHealthAttribute());

	Inventory->AddItem(Charm.ItemID, 1);
	TestTrue(TEXT("Bought: the charm is worn"), Hero.Pawn->GetEquippedItemIDs().Contains(Charm.ItemID));
	TestEqual(TEXT("EquipStats: +6 Attack Power"), Hero.Get(UAttrs::GetAttackPowerAttribute()), AttackPower + 6.f, 0.01f);
	TestEqual(TEXT("EquipStats: +1 Defense"), Hero.Get(UAttrs::GetDefenseAttribute()), Defense + 1.f, 0.01f);
	TestEqual(TEXT("EquipStats: +10 Max Poise"), Hero.Get(UAttrs::GetMaxPoiseAttribute()), MaxPoise + 10.f, 0.01f);

	// The coat replaces the Warrior's chainmail (+3 Defense): its native effect and its stats both apply.
	Inventory->AddItem(Coat.ItemID, 1);
	TestTrue(TEXT("The coat replaces the chainmail"), Hero.Pawn->GetEquippedItemIDs().Contains(Coat.ItemID) && !Hero.Pawn->GetEquippedItemIDs().Contains(FName(TEXT("Item_ChainmailArmor"))));
	TestEqual(TEXT("Native EquipEffect and EquipStats together"), Hero.Get(UAttrs::GetDefenseAttribute()), Defense + 1.f - 3.f + 2.f, 0.01f);
	TestEqual(TEXT("...the coat's +15 Max Health"), Hero.Get(UAttrs::GetMaxHealthAttribute()), MaxHealth + 15.f, 0.01f);

	// Taking them off takes their stats with them.
	Inventory->RemoveItem(Coat.ItemID, 1);
	Inventory->RemoveItem(Charm.ItemID, 1);
	TestEqual(TEXT("Unequipped: Attack Power back"), Hero.Get(UAttrs::GetAttackPowerAttribute()), AttackPower, 0.01f);
	TestEqual(TEXT("Unequipped: Defense back (chainmail again)"), Hero.Get(UAttrs::GetDefenseAttribute()), Defense, 0.01f);
	TestEqual(TEXT("Unequipped: Max Poise back"), Hero.Get(UAttrs::GetMaxPoiseAttribute()), MaxPoise, 0.01f);
	TestEqual(TEXT("Unequipped: Max Health back"), Hero.Get(UAttrs::GetMaxHealthAttribute()), MaxHealth, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsTimedConsumableTest, "ShadowGods.Items.TimedConsumableExpires", ShadowGodsCombatItemTests::Flags)
bool FShadowGodsTimedConsumableTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsCombatItemTests;
	using UAttrs = UShadowGodsCoreAttributeSet;

	FShadowGodsTestWorld TestWorld;
	FHero Hero(TestWorld);
	if (!Hero.IsValid())
	{
		AddError(TEXT("Test world setup failed"));
		return false;
	}
	AShadowGodsPlayerCharacter* Player = Hero.Pawn;
	UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
	UShadowGodsInventoryComponent* Inventory = Hero.PlayerState->InventoryComponent;
	TestTrue(TEXT("Every player has the consumable slot"), Player->HasAbilityForInput(EShadowGodsAbilityInputID::UseConsumable));
	TestTrue(TEXT("The slot is empty without consumables"), Player->GetSelectedConsumableID().IsNone() && Player->GetSlotConsumables().Num() == 0);

	// Like Item_ReckoningGin: +20 Max Poise and -2 Defense for 60 s.
	FST_ItemDefinition Gin = MakeItem(TEXT("Item_TestGin"), EShadowGodsItemType::Consumable, EShadowGodsEquipSlot::None, 22);
	Gin.UseEffect = EShadowGodsUseEffect::Buff;
	Gin.UseStats = TEXT("MaxPoise=20;Defense=-2");
	Gin.UseDurationSeconds = 60.f;
	// Like Item_Slagcake: 15% of max health over 10 s.
	FST_ItemDefinition Cake = MakeItem(TEXT("Item_TestCake"), EShadowGodsItemType::Consumable, EShadowGodsEquipSlot::None, 12);
	Cake.UseEffect = EShadowGodsUseEffect::HealOverTime;
	Cake.UseStats = TEXT("Health=0.15");
	Cake.UseDurationSeconds = 10.f;
	FScopedItemRow GinRow(TestWorld, Gin);
	FScopedItemRow CakeRow(TestWorld, Cake);
	FString Error;
	TestTrue(TEXT("The test consumables are valid rows"), ShadowGodsItemEffects::ValidateItem(Gin, Error) && ShadowGodsItemEffects::ValidateItem(Cake, Error));

	// Buying them fills the slot; the cycle key walks them in table order.
	Inventory->AddItem(Gin.ItemID, 2);
	TestEqual(TEXT("The slot takes the first consumable"), Player->GetSelectedConsumableID(), Gin.ItemID);
	Inventory->AddItem(Cake.ItemID, 1);
	TestEqual(TEXT("Both are in the slot's list"), Player->GetSlotConsumables().Num(), 2);
	TestEqual(TEXT("...and the selection stays"), Player->GetSelectedConsumableID(), Gin.ItemID);
	Player->CycleConsumable();
	TestEqual(TEXT("Cycle: the next one"), Player->GetSelectedConsumableID(), Cake.ItemID);
	Player->CycleConsumable();
	TestEqual(TEXT("Cycle: back round to the first"), Player->GetSelectedConsumableID(), Gin.ItemID);

	// Drink the gin: nothing until the swig is over, then the buff, which runs out after 60 s.
	const float MaxPoise = Hero.Get(UAttrs::GetMaxPoiseAttribute());
	const float Defense = Hero.Get(UAttrs::GetDefenseAttribute());
	TestTrue(TEXT("Using the slot starts"), ASC->TryActivateAbilityByClass(UGA_UseConsumable::StaticClass()));
	TestEqual(TEXT("Not yet drunk"), Inventory->GetItemQuantity(Gin.ItemID), 2);
	Advance(TestWorld.World, 1.f);
	TestEqual(TEXT("Drunk: one used"), Inventory->GetItemQuantity(Gin.ItemID), 1);
	TestEqual(TEXT("Buff: +20 Max Poise"), Hero.Get(UAttrs::GetMaxPoiseAttribute()), MaxPoise + 20.f, 0.01f);
	TestEqual(TEXT("Buff: -2 Defense"), Hero.Get(UAttrs::GetDefenseAttribute()), Defense - 2.f, 0.01f);
	Advance(TestWorld.World, 55.f);
	TestEqual(TEXT("Still on after 56 s"), Hero.Get(UAttrs::GetMaxPoiseAttribute()), MaxPoise + 20.f, 0.01f);
	Advance(TestWorld.World, 6.f);
	TestEqual(TEXT("Expired: Max Poise back"), Hero.Get(UAttrs::GetMaxPoiseAttribute()), MaxPoise, 0.01f);
	TestEqual(TEXT("Expired: Defense back"), Hero.Get(UAttrs::GetDefenseAttribute()), Defense, 0.01f);

	// Eat the cake: health comes back a tick at a second, 15% of the maximum in all, then stops.
	Player->CycleConsumable();
	TestEqual(TEXT("Cycle to the cake"), Player->GetSelectedConsumableID(), Cake.ItemID);
	const float MaxHealth = Player->GetMaxHealth();
	ASC->SetNumericAttributeBase(UAttrs::GetHealthAttribute(), MaxHealth * 0.5f);
	TestTrue(TEXT("Eating starts"), ASC->TryActivateAbilityByClass(UGA_UseConsumable::StaticClass()));
	Advance(TestWorld.World, 1.f);
	TestEqual(TEXT("The last cake is gone"), Inventory->GetItemQuantity(Cake.ItemID), 0);
	TestEqual(TEXT("...and the slot moved back to the gin"), Player->GetSelectedConsumableID(), Gin.ItemID);
	Advance(TestWorld.World, 5.f);
	const float Midway = Player->GetHealth();
	TestTrue(TEXT("Healing over time: partly healed midway"), Midway > MaxHealth * 0.5f + 1.f && Midway < MaxHealth * 0.65f - 1.f);
	Advance(TestWorld.World, 6.f);
	TestEqual(TEXT("Healed 15% in all"), Player->GetHealth(), MaxHealth * 0.65f, MaxHealth * 0.001f);
	Advance(TestWorld.World, 5.f);
	TestEqual(TEXT("...and no more after it ends"), Player->GetHealth(), MaxHealth * 0.65f, MaxHealth * 0.001f);

	// Rows the slot rejects: a timed use without a duration, a stat a restore can't name.
	FST_ItemDefinition Broken = Gin;
	Broken.UseDurationSeconds = 0.f;
	TestFalse(TEXT("A Buff needs a duration"), ShadowGodsItemEffects::ValidateItem(Broken, Error));
	Broken = Cake;
	Broken.UseEffect = EShadowGodsUseEffect::Restore;
	Broken.UseStats = TEXT("AttackPower=0.5");
	Broken.UseDurationSeconds = 0.f;
	TestFalse(TEXT("Restore names vitals only"), ShadowGodsItemEffects::ValidateItem(Broken, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsShopWorldEventTest, "ShadowGods.Items.ShopRowsFollowWorldEvents", ShadowGodsCombatItemTests::Flags)
bool FShadowGodsShopWorldEventTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsCombatItemTests;
	FShadowGodsTestWorld TestWorld;
	FHero Hero(TestWorld);
	AShadowGodsGameState* GameState = TestWorld.World->GetGameState<AShadowGodsGameState>();
	const UShadowGodsDataSubsystem* Data = UShadowGodsDataSubsystem::Get(TestWorld.World);
	UDataTable* Shops = Data ? Data->GetShops() : nullptr;
	AActor* Stall = TestWorld.Spawn<AActor>();
	if (!Hero.IsValid() || !GameState || !Shops || !Stall)
	{
		AddError(TEXT("Test world setup failed"));
		return false;
	}
	UShadowGodsVendorComponent* Vendor = NewObject<UShadowGodsVendorComponent>(Stall, TEXT("TestVendor"));
	Vendor->ShopID = TEXT("Shop_TestStall");
	Vendor->RegisterComponent();

	// Potions always; tonics only once Galeport's beacon is lit.
	FST_ShopEntry Always;
	Always.ShopID = Vendor->ShopID;
	Always.ItemID = TEXT("Item_HealingPotion");
	Always.Price = 10;
	FST_ShopEntry Gated = Always;
	Gated.ItemID = TEXT("Item_StaminaTonic");
	Gated.Price = 8;
	Gated.RequiredWorldEvent = TEXT("Event_GaleportBeaconLit");
	Shops->AddRow(TEXT("Shop_TestStall__Always"), Always);
	Shops->AddRow(TEXT("Shop_TestStall__Gated"), Gated);
	ON_SCOPE_EXIT
	{
		Shops->RemoveRow(TEXT("Shop_TestStall__Always"));
		Shops->RemoveRow(TEXT("Shop_TestStall__Gated"));
	};

	auto Sells = [Vendor](FName ItemID)
	{
		return Vendor->GetStock().ContainsByPredicate([ItemID](const FST_ShopEntry* Entry) { return Entry->ItemID == ItemID; });
	};
	TestTrue(TEXT("An ungated row is always sold"), Sells(Always.ItemID));
	TestFalse(TEXT("A gated row waits for its world event"), Sells(Gated.ItemID));
	Hero.PlayerState->Currency = 100;
	TestFalse(TEXT("...and can't be bought meanwhile"), Vendor->ServerRequestPurchaseItem(Hero.PlayerState, Gated.ItemID, 1));

	GameState->SetWorldStateTag(FGameplayTag::RequestGameplayTag(TEXT("Event_GaleportBeaconLit")), true);
	TestTrue(TEXT("The event set: the row is sold"), Sells(Gated.ItemID));
	const int32 Tonics = Hero.PlayerState->InventoryComponent->GetItemQuantity(Gated.ItemID);
	TestTrue(TEXT("...and can be bought"), Vendor->ServerRequestPurchaseItem(Hero.PlayerState, Gated.ItemID, 1));
	TestEqual(TEXT("Bought one"), Hero.PlayerState->InventoryComponent->GetItemQuantity(Gated.ItemID), Tonics + 1);

	GameState->SetWorldStateTag(FGameplayTag::RequestGameplayTag(TEXT("Event_GaleportBeaconLit")), false);
	TestFalse(TEXT("The event cleared: off the shelf again"), Sells(Gated.ItemID));
	return true;
}

#endif
