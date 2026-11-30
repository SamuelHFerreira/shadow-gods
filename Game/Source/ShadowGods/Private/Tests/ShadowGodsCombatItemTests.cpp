#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AI/Enemies/ShadowGodsEnemyCharacterBase.h"
#include "Art/ShadowGodsCharacterLook.h"
#include "Art/ShadowGodsGearKit.h"
#include "Data/ShadowGodsCoreTypes.h"
#include "Data/ShadowGodsDataSubsystem.h"
#include "Engine/DataTable.h"
#include "UObject/UObjectIterator.h"

namespace ShadowGodsCombatItemTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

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

#endif
