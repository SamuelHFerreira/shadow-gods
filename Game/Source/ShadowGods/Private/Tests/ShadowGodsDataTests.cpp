#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Core/ShadowGodsDifficulty.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Items/ShadowGodsItemEffects.h"
#include "Items/ShadowGodsItemTypes.h"
#include "Items/ShadowGodsVessels.h"
#include "Progression/ShadowGodsProgressionSubsystem.h"
#include "Quests/ShadowGodsQuestTypes.h"
#include "World/ShadowGodsContinentTypes.h"
#include "Engine/DataTable.h"
#include "GameplayTagsManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"

namespace ShadowGodsDataTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	struct FTableSpec
	{
		const TCHAR* Name;
		UScriptStruct* Struct;
	};

	TArray<FTableSpec> AllTables()
	{
		return {
			{ TEXT("DT_Races"), FST_RaceDefinition::StaticStruct() },
			{ TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct() },
			{ TEXT("DT_Talents"), FST_TalentDefinition::StaticStruct() },
			{ TEXT("DT_UnlockConditions"), FST_UnlockCondition::StaticStruct() },
			{ TEXT("DT_Items"), FST_ItemDefinition::StaticStruct() },
			{ TEXT("DT_Shop_Starting"), FST_ShopEntry::StaticStruct() },
			{ TEXT("DT_Continents"), FST_ContinentDefinition::StaticStruct() },
			{ TEXT("DT_Lanes"), FST_SkyLane::StaticStruct() },
			{ TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct() },
		};
	}

	UDataTable* Load(const TCHAR* Name, UScriptStruct* Struct, TArray<FString>* Problems = nullptr)
	{
		return UShadowGodsDataSubsystem::LoadTable(GetTransientPackage(), Name, Struct, Problems);
	}

	/** Raw CSV cells by row name and column - the base CSV and every continent part - to compare against what the importer resolved. */
	TMap<FName, TMap<FString, FString>> ReadRawCsv(const TCHAR* Name)
	{
		TMap<FName, TMap<FString, FString>> Result;
		TArray<FString> Files = { FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data"), FString(Name) + TEXT(".csv")) };
		if (const TCHAR* PartName = UShadowGodsDataSubsystem::GetPartName(Name))
		{
			Files.Append(UShadowGodsDataSubsystem::GetPartFiles(PartName));
		}
		for (const FString& File : Files)
		{
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *File))
			{
				continue;
			}
			const FCsvParser Parser(MoveTemp(Text));
			const FCsvParser::FRows& Rows = Parser.GetRows();
			for (int32 RowIndex = 1; RowIndex < Rows.Num(); ++RowIndex)
			{
				const FName RowName(Rows[RowIndex][0]);
				if (Result.Contains(RowName))
				{
					continue; // the first definition is the one the table keeps
				}
				TMap<FString, FString>& Cells = Result.Add(RowName);
				for (int32 Column = 0; Column < Rows[0].Num() && Column < Rows[RowIndex].Num(); ++Column)
				{
					Cells.Add(Rows[0][Column], Rows[RowIndex][Column]);
				}
			}
		}
		return Result;
	}

	bool IsRegisteredTag(FName TagName)
	{
		return FGameplayTag::RequestGameplayTag(TagName, false).IsValid();
	}

	/**
	 * The generic item-effect and shop world-event columns (kingdoms plan, P0-C): every item's
	 * EquipStats and use columns parse and fit the item, and every shop row's RequiredWorldEvent is
	 * a registered tag. Part of ShadowGods.Data.CrossReferencesExist.
	 */
	void CheckItemEffectsAndShopEvents(FAutomationTestBase& Test, const UDataTable& Items, const UDataTable& Shops)
	{
		for (const TPair<FName, uint8*>& Row : Items.GetRowMap())
		{
			FString Error;
			const bool bValid = ShadowGodsItemEffects::ValidateItem(*reinterpret_cast<const FST_ItemDefinition*>(Row.Value), Error);
			Test.TestTrue(FString::Printf(TEXT("Item %s: EquipStats and use columns are valid%s"), *Row.Key.ToString(), bValid ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *Error)), bValid);
		}
		for (const TPair<FName, uint8*>& Row : Shops.GetRowMap())
		{
			const FST_ShopEntry& Entry = *reinterpret_cast<const FST_ShopEntry*>(Row.Value);
			if (!Entry.RequiredWorldEvent.IsNone())
			{
				Test.TestTrue(FString::Printf(TEXT("Shop row %s: RequiredWorldEvent %s is a registered tag"), *Row.Key.ToString(), *Entry.RequiredWorldEvent.ToString()), IsRegisteredTag(Entry.RequiredWorldEvent));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsTablesLoadTest, "ShadowGods.Data.TablesLoadWithoutProblems", ShadowGodsDataTests::Flags)
bool FShadowGodsTablesLoadTest::RunTest(const FString& Parameters)
{
	for (const ShadowGodsDataTests::FTableSpec& Spec : ShadowGodsDataTests::AllTables())
	{
		TArray<FString> Problems;
		const UDataTable* Table = ShadowGodsDataTests::Load(Spec.Name, Spec.Struct, &Problems);
		if (!TestNotNull(FString::Printf(TEXT("%s loads"), Spec.Name), Table))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s has rows"), Spec.Name), Table->GetRowMap().Num() > 0);
		for (const FString& Problem : Problems)
		{
			AddError(FString::Printf(TEXT("%s: %s"), Spec.Name, *Problem));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsClassReferencesTest, "ShadowGods.Data.ClassReferencesResolve", ShadowGodsDataTests::Flags)
bool FShadowGodsClassReferencesTest::RunTest(const FString& Parameters)
{
	// Every non-empty ability/effect cell must resolve to a class - a typo silently leaves the
	// talent with nothing to grant.
	auto CheckColumn = [this](const TCHAR* TableName, UScriptStruct* Struct, const TCHAR* Column, TFunctionRef<UClass*(const uint8*)> Getter)
	{
		const UDataTable* Table = ShadowGodsDataTests::Load(TableName, Struct);
		const TMap<FName, TMap<FString, FString>> Raw = ShadowGodsDataTests::ReadRawCsv(TableName);
		if (!Table)
		{
			AddError(FString::Printf(TEXT("%s failed to load"), TableName));
			return;
		}
		for (const TPair<FName, uint8*>& Row : Table->GetRowMap())
		{
			const FString* Cell = Raw.Contains(Row.Key) ? Raw[Row.Key].Find(Column) : nullptr;
			if (Cell && !Cell->IsEmpty())
			{
				TestNotNull(FString::Printf(TEXT("%s.%s.%s ('%s') resolves"), TableName, *Row.Key.ToString(), Column, **Cell), Getter(Row.Value));
			}
		}
	};

	// Array cells must be written "(A,B)": a bare "A" silently imports as an empty array (this hid
	// every talent prerequisite until the CSV was fixed).
	auto CheckArrayColumn = [this](const TCHAR* TableName, UScriptStruct* Struct, const TCHAR* Column, TFunctionRef<int32(const uint8*)> Count)
	{
		const UDataTable* Table = ShadowGodsDataTests::Load(TableName, Struct);
		const TMap<FName, TMap<FString, FString>> Raw = ShadowGodsDataTests::ReadRawCsv(TableName);
		if (!Table)
		{
			return;
		}
		for (const TPair<FName, uint8*>& Row : Table->GetRowMap())
		{
			const FString* Cell = Raw.Contains(Row.Key) ? Raw[Row.Key].Find(Column) : nullptr;
			if (Cell && !Cell->IsEmpty())
			{
				TArray<FString> Parts;
				Cell->Replace(TEXT("("), TEXT("")).Replace(TEXT(")"), TEXT("")).ParseIntoArray(Parts, TEXT(","));
				TestEqual(FString::Printf(TEXT("%s.%s.%s ('%s') imports every entry"), TableName, *Row.Key.ToString(), Column, **Cell), Count(Row.Value), Parts.Num());
			}
		}
	};
	CheckArrayColumn(TEXT("DT_Talents"), FST_TalentDefinition::StaticStruct(), TEXT("PrerequisiteTalentIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_TalentDefinition*>(Row)->PrerequisiteTalentIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct(), TEXT("StartingTalentIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_ClassDefinition*>(Row)->StartingTalentIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct(), TEXT("AvailableTalentTreeIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_ClassDefinition*>(Row)->AvailableTalentTreeIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct(), TEXT("StartingItemIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_ClassDefinition*>(Row)->StartingItemIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Items"), FST_ItemDefinition::StaticStruct(), TEXT("RestrictedToClassIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_ItemDefinition*>(Row)->RestrictedToClassIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct(), TEXT("PrerequisiteQuestIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_QuestDefinition*>(Row)->PrerequisiteQuestIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct(), TEXT("RestrictedToClassIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_QuestDefinition*>(Row)->RestrictedToClassIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct(), TEXT("AnyPrerequisiteQuestIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_QuestDefinition*>(Row)->AnyPrerequisiteQuestIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct(), TEXT("ExclusiveWithQuestIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_QuestDefinition*>(Row)->ExclusiveWithQuestIDs.Num(); });
	CheckArrayColumn(TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct(), TEXT("ClosesQuestIDs"), [](const uint8* Row) { return reinterpret_cast<const FST_QuestDefinition*>(Row)->ClosesQuestIDs.Num(); });

	CheckColumn(TEXT("DT_Talents"), FST_TalentDefinition::StaticStruct(), TEXT("GrantedAbilityClass"), [](const uint8* Row) { return reinterpret_cast<const FST_TalentDefinition*>(Row)->GrantedAbilityClass.Get(); });
	CheckColumn(TEXT("DT_Talents"), FST_TalentDefinition::StaticStruct(), TEXT("GrantedPassiveEffect"), [](const uint8* Row) { return reinterpret_cast<const FST_TalentDefinition*>(Row)->GrantedPassiveEffect.Get(); });
	CheckColumn(TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct(), TEXT("StartingAttributesEffect"), [](const uint8* Row) { return reinterpret_cast<const FST_ClassDefinition*>(Row)->StartingAttributesEffect.Get(); });
	CheckColumn(TEXT("DT_Races"), FST_RaceDefinition::StaticStruct(), TEXT("StatModifierEffect"), [](const uint8* Row) { return reinterpret_cast<const FST_RaceDefinition*>(Row)->StatModifierEffect.Get(); });
	CheckColumn(TEXT("DT_Items"), FST_ItemDefinition::StaticStruct(), TEXT("EquipEffect"), [](const uint8* Row) { return reinterpret_cast<const FST_ItemDefinition*>(Row)->EquipEffect.Get(); });

	// Every wearable item does something when worn: a native EquipEffect or generic EquipStats.
	if (const UDataTable* Items = ShadowGodsDataTests::Load(TEXT("DT_Items"), FST_ItemDefinition::StaticStruct()))
	{
		for (const TPair<FName, uint8*>& Row : Items->GetRowMap())
		{
			const FST_ItemDefinition& Item = *reinterpret_cast<const FST_ItemDefinition*>(Row.Value);
			if (Item.EquipSlot != EShadowGodsEquipSlot::None)
			{
				TestTrue(FString::Printf(TEXT("Wearable %s has an EquipEffect or EquipStats"), *Row.Key.ToString()), Item.EquipEffect.Get() != nullptr || !Item.EquipStats.IsEmpty());
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsCrossReferencesTest, "ShadowGods.Data.CrossReferencesExist", ShadowGodsDataTests::Flags)
bool FShadowGodsCrossReferencesTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsDataTests;
	const UDataTable* Classes = Load(TEXT("DT_Classes"), FST_ClassDefinition::StaticStruct());
	const UDataTable* Races = Load(TEXT("DT_Races"), FST_RaceDefinition::StaticStruct());
	const UDataTable* Talents = Load(TEXT("DT_Talents"), FST_TalentDefinition::StaticStruct());
	const UDataTable* Conditions = Load(TEXT("DT_UnlockConditions"), FST_UnlockCondition::StaticStruct());
	const UDataTable* Items = Load(TEXT("DT_Items"), FST_ItemDefinition::StaticStruct());
	const UDataTable* Shops = Load(TEXT("DT_Shop_Starting"), FST_ShopEntry::StaticStruct());
	const UDataTable* Quests = Load(TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct());
	if (!Classes || !Races || !Talents || !Conditions || !Items || !Shops || !Quests)
	{
		AddError(TEXT("A table failed to load"));
		return false;
	}

	auto Has = [](const UDataTable* Table, FName Row) { return Table->GetRowMap().Contains(Row); };

	TSet<FName> TalentTrees;
	for (const TPair<FName, uint8*>& Row : Talents->GetRowMap())
	{
		const FST_TalentDefinition& Talent = *reinterpret_cast<const FST_TalentDefinition*>(Row.Value);
		TestEqual(FString::Printf(TEXT("Talent %s row name matches TalentID"), *Row.Key.ToString()), Talent.TalentID, Row.Key);
		TalentTrees.Add(Talent.TalentTreeID);
		for (const FName& Prereq : Talent.PrerequisiteTalentIDs)
		{
			TestTrue(FString::Printf(TEXT("Talent %s prerequisite %s exists"), *Row.Key.ToString(), *Prereq.ToString()), Has(Talents, Prereq));
		}
		if (!Talent.UnlockConditionID.IsNone())
		{
			TestTrue(FString::Printf(TEXT("Talent %s unlock condition %s exists"), *Row.Key.ToString(), *Talent.UnlockConditionID.ToString()), Has(Conditions, Talent.UnlockConditionID));
		}
	}

	for (const TPair<FName, uint8*>& Row : Classes->GetRowMap())
	{
		const FST_ClassDefinition& Class = *reinterpret_cast<const FST_ClassDefinition*>(Row.Value);
		for (const FName& TalentID : Class.StartingTalentIDs)
		{
			TestTrue(FString::Printf(TEXT("Class %s starting talent %s exists"), *Row.Key.ToString(), *TalentID.ToString()), Has(Talents, TalentID));
		}
		for (const FName& Tree : Class.AvailableTalentTreeIDs)
		{
			TestTrue(FString::Printf(TEXT("Class %s talent tree %s has talents"), *Row.Key.ToString(), *Tree.ToString()), TalentTrees.Contains(Tree));
		}
		for (const FName& ItemID : Class.StartingItemIDs)
		{
			TestTrue(FString::Printf(TEXT("Class %s starting item %s exists"), *Row.Key.ToString(), *ItemID.ToString()), Has(Items, ItemID));
		}

		// A promoted class (the Captain) builds on the class it is earned from, which must be a starting class.
		if (!Class.PromotedFromClassID.IsNone())
		{
			const FST_ClassDefinition* From = Classes->FindRow<FST_ClassDefinition>(Class.PromotedFromClassID, TEXT("Test"), false);
			TestTrue(FString::Printf(TEXT("Class %s is promoted from %s, a starting class"), *Row.Key.ToString(), *Class.PromotedFromClassID.ToString()), From && From->PromotedFromClassID.IsNone());
			continue; // it keeps that class's light attack
		}

		// Every class must be able to fight: one starting talent has to grant a LightAttack ability.
		bool bHasLightAttack = false;
		for (const FName& TalentID : Class.StartingTalentIDs)
		{
			const FST_TalentDefinition* Talent = Talents->FindRow<FST_TalentDefinition>(TalentID, TEXT("Test"), false);
			bHasLightAttack |= Talent && Talent->GrantedAbilityClass && Talent->DefaultInputID == EShadowGodsAbilityInputID::LightAttack;
		}
		TestTrue(FString::Printf(TEXT("Class %s starts with a LightAttack ability"), *Row.Key.ToString()), bHasLightAttack);
	}

	for (const TPair<FName, uint8*>& Row : Conditions->GetRowMap())
	{
		const FST_UnlockCondition& Condition = *reinterpret_cast<const FST_UnlockCondition*>(Row.Value);
		if (Condition.Type == EShadowGodsUnlockConditionType::QuestComplete || Condition.Type == EShadowGodsUnlockConditionType::WorldEventComplete)
		{
			TestTrue(FString::Printf(TEXT("Unlock condition %s target %s is a registered tag"), *Row.Key.ToString(), *Condition.TargetID.ToString()), IsRegisteredTag(Condition.TargetID));
		}
		if (Condition.Type == EShadowGodsUnlockConditionType::QuestComplete)
		{
			TestTrue(FString::Printf(TEXT("Unlock condition %s quest %s exists in DT_Quests"), *Row.Key.ToString(), *Condition.TargetID.ToString()), Has(Quests, Condition.TargetID));
		}
	}

	for (const TPair<FName, uint8*>& Row : Shops->GetRowMap())
	{
		const FST_ShopEntry& Entry = *reinterpret_cast<const FST_ShopEntry*>(Row.Value);
		TestTrue(FString::Printf(TEXT("Shop row %s item %s exists"), *Row.Key.ToString(), *Entry.ItemID.ToString()), Has(Items, Entry.ItemID));
		TestTrue(FString::Printf(TEXT("Shop row %s has a positive price"), *Row.Key.ToString()), Entry.Price > 0);
	}
	CheckItemEffectsAndShopEvents(*this, *Items, *Shops);

	int32 SliceEndings = 0;
	for (const TPair<FName, uint8*>& Row : Quests->GetRowMap())
	{
		const FST_QuestDefinition& Quest = *reinterpret_cast<const FST_QuestDefinition*>(Row.Value);
		TestEqual(FString::Printf(TEXT("Quest %s row name matches QuestID"), *Row.Key.ToString()), Quest.QuestID, Row.Key);
		TestTrue(FString::Printf(TEXT("Quest %s is a registered gameplay tag"), *Row.Key.ToString()), IsRegisteredTag(Quest.QuestID));
		TestTrue(FString::Printf(TEXT("Quest %s has a positive objective count"), *Row.Key.ToString()), Quest.ObjectiveCount > 0);
		for (const FName& Prereq : Quest.PrerequisiteQuestIDs)
		{
			TestTrue(FString::Printf(TEXT("Quest %s prerequisite %s exists"), *Row.Key.ToString(), *Prereq.ToString()), Has(Quests, Prereq));
		}
		for (const FName& Prereq : Quest.AnyPrerequisiteQuestIDs)
		{
			TestTrue(FString::Printf(TEXT("Quest %s any-of prerequisite %s exists"), *Row.Key.ToString(), *Prereq.ToString()), Has(Quests, Prereq));
		}
		for (const FName& Other : Quest.ExclusiveWithQuestIDs)
		{
			TestTrue(FString::Printf(TEXT("Quest %s is exclusive with %s, which exists"), *Row.Key.ToString(), *Other.ToString()), Has(Quests, Other) && Other != Row.Key);
		}
		for (const FName& Other : Quest.ClosesQuestIDs)
		{
			TestTrue(FString::Printf(TEXT("Quest %s closes %s, which exists"), *Row.Key.ToString(), *Other.ToString()), Has(Quests, Other) && Other != Row.Key);
		}
		if (!Quest.CompletionWorldEventID.IsNone())
		{
			TestTrue(FString::Printf(TEXT("Quest %s world event %s is a registered tag"), *Row.Key.ToString(), *Quest.CompletionWorldEventID.ToString()), IsRegisteredTag(Quest.CompletionWorldEventID));
		}
		if (!Quest.RewardItemID.IsNone())
		{
			TestTrue(FString::Printf(TEXT("Quest %s reward item %s exists"), *Row.Key.ToString(), *Quest.RewardItemID.ToString()), Has(Items, Quest.RewardItemID));
		}
		if (!Quest.RewardTalentID.IsNone())
		{
			TestTrue(FString::Printf(TEXT("Quest %s reward talent %s exists"), *Row.Key.ToString(), *Quest.RewardTalentID.ToString()), Has(Talents, Quest.RewardTalentID));
		}
		for (const FName& ClassID : Quest.RestrictedToClassIDs)
		{
			TestTrue(FString::Printf(TEXT("Quest %s class %s exists"), *Row.Key.ToString(), *ClassID.ToString()), Has(Classes, ClassID));
		}
		if (!Quest.RewardClassID.IsNone())
		{
			// A promotion quest: only the class it promotes from may take it.
			const FST_ClassDefinition* Promoted = Classes->FindRow<FST_ClassDefinition>(Quest.RewardClassID, TEXT("Test"), false);
			TestTrue(FString::Printf(TEXT("Quest %s promotes to %s, a promoted class"), *Row.Key.ToString(), *Quest.RewardClassID.ToString()), Promoted && !Promoted->PromotedFromClassID.IsNone());
			TestTrue(FString::Printf(TEXT("Quest %s is restricted to the class it promotes from"), *Row.Key.ToString()),
				Promoted && Quest.RestrictedToClassIDs.Num() == 1 && Quest.RestrictedToClassIDs[0] == Promoted->PromotedFromClassID);
		}
		SliceEndings += Quest.bEndsVerticalSlice ? 1 : 0;
	}
	TestEqual(TEXT("Exactly one quest ends the vertical slice"), SliceEndings, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsVesselsResolveTest, "ShadowGods.Data.VesselsResolve", ShadowGodsDataTests::Flags)
bool FShadowGodsVesselsResolveTest::RunTest(const FString& Parameters)
{
	// The vessel catalogue (ShadowGodsVessels.h) and the CSV rows agree: every vessel is an item
	// named as the catalogue names her, the shipyard sells the six classes at their value, the
	// warships are for Captains, and the Captain's first command hands over the Wren's Lantern.
	using namespace ShadowGodsDataTests;
	const UDataTable* Items = Load(TEXT("DT_Items"), FST_ItemDefinition::StaticStruct());
	const UDataTable* Shops = Load(TEXT("DT_Shop_Starting"), FST_ShopEntry::StaticStruct());
	const UDataTable* Quests = Load(TEXT("DT_Quests"), FST_QuestDefinition::StaticStruct());
	if (!Items || !Shops || !Quests)
	{
		AddError(TEXT("A table failed to load"));
		return false;
	}

	TSet<FName> Sold;
	for (const TPair<FName, uint8*>& Row : Shops->GetRowMap())
	{
		const FST_ShopEntry& Entry = *reinterpret_cast<const FST_ShopEntry*>(Row.Value);
		const FST_ItemDefinition* Item = Items->FindRow<FST_ItemDefinition>(Entry.ItemID, TEXT("Test"), false);
		const bool bVessel = Item && Item->ItemType == EShadowGodsItemType::Vessel;
		TestTrue(FString::Printf(TEXT("Shop row %s: ships are sold at the shipyard, and it sells only ships"), *Row.Key.ToString()), bVessel == (Entry.ShopID == TEXT("Shop_Galeport_Shipyard")));
		if (bVessel)
		{
			Sold.Add(Entry.ItemID);
			TestEqual(FString::Printf(TEXT("%s is listed at her value"), *Entry.ItemID.ToString()), Entry.Price, Item->BaseValue);
			TestEqual(FString::Printf(TEXT("%s never runs out"), *Entry.ItemID.ToString()), Entry.StockCount, -1);
		}
	}

	int32 Classes = 0;
	for (const FShadowGodsVesselInfo& Vessel : ShadowGodsVessels::GetCatalogue())
	{
		const FString ID = Vessel.ItemID.ToString();
		const FST_ItemDefinition* Item = Items->FindRow<FST_ItemDefinition>(Vessel.ItemID, TEXT("Test"), false);
		if (!TestNotNull(FString::Printf(TEXT("%s is an item"), *ID), Item))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s is a Vessel"), *ID), Item->ItemType == EShadowGodsItemType::Vessel);
		TestTrue(FString::Printf(TEXT("%s is never worn"), *ID), Item->EquipSlot == EShadowGodsEquipSlot::None);
		TestEqual(FString::Printf(TEXT("%s's DisplayName in DT_Items.csv reads as the catalogue names her"), *ID), Item->DisplayName.ToString(), ShadowGodsVessels::GetDisplayName(Vessel));
		TestTrue(FString::Printf(TEXT("%s has a value"), *ID), Item->BaseValue > 0);
		TestTrue(FString::Printf(TEXT("%s has her facts"), *ID), Vessel.ClassName && Vessel.Kind && Vessel.Crew && Vessel.RoleLine && Vessel.FallbackDesign && Vessel.LengthMeters > 0.f);
		// A named ship wears her own livery of her class's kit mesh (SGDE: Airship_Tern_WrensLantern).
		const FString Kit = Vessel.KitLivery ? FString::Printf(TEXT("%s_%s"), Vessel.ClassName, Vessel.KitLivery) : FString(Vessel.ClassName);
		TestEqual(FString::Printf(TEXT("%s's kit mesh"), *ID), ShadowGodsVessels::GetKitMeshPath(Vessel),
			FString::Printf(TEXT("/ShadowGodsArt/Meshes/Airships/SM_Airship_%s.SM_Airship_%s"), *Kit, *Kit));
		TestTrue(FString::Printf(TEXT("%s: only a named ship has a livery of her own"), *ID), (Vessel.KitLivery != nullptr) == (Vessel.ShipName != nullptr));
		const bool bWarship = Vessel.ItemID == TEXT("Vessel_Skua") || Vessel.ItemID == TEXT("Vessel_Albatross");
		TestTrue(FString::Printf(TEXT("%s: %s"), *ID, bWarship ? TEXT("Captains only") : TEXT("anyone may buy her")),
			bWarship ? Item->RestrictedToClassIDs == TArray<FName>({ TEXT("Class_Captain") }) : Item->RestrictedToClassIDs.Num() == 0);
		// The broker's list is the six classes; a named ship is never sold.
		TestTrue(FString::Printf(TEXT("%s: sold if and only if she's a stock class"), *ID), Sold.Contains(Vessel.ItemID) == (Vessel.ShipName == nullptr));
		Classes += Vessel.ShipName ? 0 : 1;
	}
	TestEqual(TEXT("Six classes"), Classes, 6);
	TestEqual(TEXT("The shipyard sells every class"), Sold.Num(), 6);
	for (const TPair<FName, uint8*>& Row : Items->GetRowMap())
	{
		const FST_ItemDefinition& Item = *reinterpret_cast<const FST_ItemDefinition*>(Row.Value);
		if (Item.ItemType == EShadowGodsItemType::Vessel)
		{
			TestNotNull(FString::Printf(TEXT("Vessel item %s is in the catalogue"), *Row.Key.ToString()), ShadowGodsVessels::Find(Row.Key));
		}
	}

	const FST_QuestDefinition* FirstCommand = Quests->FindRow<FST_QuestDefinition>(TEXT("Quest_Cap_FirstCommand"), TEXT("Test"), false);
	if (TestNotNull(TEXT("Quest_Cap_FirstCommand"), FirstCommand))
	{
		TestEqual(TEXT("The first command rewards the Wren's Lantern"), FirstCommand->RewardItemID, FName(TEXT("Vessel_WrensLantern")));
		TestEqual(TEXT("One of her"), FirstCommand->RewardItemCount, 1);
		TestTrue(TEXT("Kael's line has her at seventy feet"), FirstCommand->CompletionText.ToString().Contains(TEXT("seventy feet of ironwood")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsDifficultyOrderingTest, "ShadowGods.Difficulty.EasyIsEasierThanNormalIsEasierThanHard", ShadowGodsDataTests::Flags)
bool FShadowGodsDifficultyOrderingTest::RunTest(const FString& Parameters)
{
	const FShadowGodsDifficultySettings Easy = ShadowGodsDifficulty::GetSettings(EShadowGodsDifficulty::Easy);
	const FShadowGodsDifficultySettings Normal = ShadowGodsDifficulty::GetSettings(EShadowGodsDifficulty::Normal);
	const FShadowGodsDifficultySettings Hard = ShadowGodsDifficulty::GetSettings(EShadowGodsDifficulty::Hard);

	auto Ordered = [this](const TCHAR* Knob, float E, float N, float H, bool bHigherIsEasier)
	{
		const bool bOk = bHigherIsEasier ? (E >= N && N >= H) : (E <= N && N <= H);
		TestTrue(FString::Printf(TEXT("%s is ordered Easy %.2f / Normal %.2f / Hard %.2f"), Knob, E, N, H), bOk);
	};
	Ordered(TEXT("EnemyHealthMultiplier"), Easy.EnemyHealthMultiplier, Normal.EnemyHealthMultiplier, Hard.EnemyHealthMultiplier, false);
	Ordered(TEXT("EnemyDamageMultiplier"), Easy.EnemyDamageMultiplier, Normal.EnemyDamageMultiplier, Hard.EnemyDamageMultiplier, false);
	Ordered(TEXT("EnemyPoiseDamageMultiplier"), Easy.EnemyPoiseDamageMultiplier, Normal.EnemyPoiseDamageMultiplier, Hard.EnemyPoiseDamageMultiplier, false);
	Ordered(TEXT("EnemyWindupMultiplier"), Easy.EnemyWindupMultiplier, Normal.EnemyWindupMultiplier, Hard.EnemyWindupMultiplier, true);
	Ordered(TEXT("EnemyRecoveryMultiplier"), Easy.EnemyRecoveryMultiplier, Normal.EnemyRecoveryMultiplier, Hard.EnemyRecoveryMultiplier, true);
	Ordered(TEXT("EnemyAggroRadiusMultiplier"), Easy.EnemyAggroRadiusMultiplier, Normal.EnemyAggroRadiusMultiplier, Hard.EnemyAggroRadiusMultiplier, false);
	Ordered(TEXT("MaxSimultaneousAttackers"), Easy.MaxSimultaneousAttackers, Normal.MaxSimultaneousAttackers, Hard.MaxSimultaneousAttackers, false);
	Ordered(TEXT("FreePotionRefill"), Easy.FreePotionRefill, Normal.FreePotionRefill, Hard.FreePotionRefill, true);
	Ordered(TEXT("PotionHealFraction"), Easy.PotionHealFraction, Normal.PotionHealFraction, Hard.PotionHealFraction, true);
	Ordered(TEXT("PerfectBlockWindowSeconds"), Easy.PerfectBlockWindowSeconds, Normal.PerfectBlockWindowSeconds, Hard.PerfectBlockWindowSeconds, true);

	TestEqual(TEXT("'easy' parses"), ShadowGodsDifficulty::FromString(TEXT("EASY"), EShadowGodsDifficulty::Hard), EShadowGodsDifficulty::Easy);
	TestEqual(TEXT("unknown falls back"), ShadowGodsDifficulty::FromString(TEXT("nightmare"), EShadowGodsDifficulty::Normal), EShadowGodsDifficulty::Normal);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsExperienceCurveTest, "ShadowGods.Progression.ExperienceCurve", ShadowGodsDataTests::Flags)
bool FShadowGodsExperienceCurveTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Level 1 needs no XP"), UShadowGodsProgressionSubsystem::GetExperienceForLevel(1), 0);
	TestEqual(TEXT("Level 2 needs 100 XP"), UShadowGodsProgressionSubsystem::GetExperienceForLevel(2), 100);
	for (int32 Level = 2; Level <= UShadowGodsProgressionSubsystem::MaxCharacterLevel; ++Level)
	{
		const int32 Step = UShadowGodsProgressionSubsystem::GetExperienceForLevel(Level) - UShadowGodsProgressionSubsystem::GetExperienceForLevel(Level - 1);
		const int32 PreviousStep = UShadowGodsProgressionSubsystem::GetExperienceForLevel(Level - 1) - UShadowGodsProgressionSubsystem::GetExperienceForLevel(FMath::Max(1, Level - 2));
		TestTrue(FString::Printf(TEXT("Level %d costs more than the one before"), Level), Step > PreviousStep || Level == 2);
	}
	// The four kingdoms take the cap from 10 to 20 on the same curve (GDD/world-map.md).
	TestEqual(TEXT("The level cap is 20"), UShadowGodsProgressionSubsystem::MaxCharacterLevel, 20);
	TestEqual(TEXT("Level 10 still needs 4,500 XP"), UShadowGodsProgressionSubsystem::GetExperienceForLevel(10), 4500);
	TestEqual(TEXT("Level 20 needs 19,000 XP"), UShadowGodsProgressionSubsystem::GetExperienceForLevel(20), 19000);
	return true;
}

#endif
