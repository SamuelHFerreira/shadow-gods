#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Art/ShadowGodsGearKit.h"

namespace ShadowGodsGearKitTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** Every look the art component dresses from the gear kit (registered in ShadowGodsLooks). */
	const TCHAR* const Archetypes[] = {
		TEXT("Class_Warrior"), TEXT("Class_Cleric"), TEXT("Class_Sorcerer"), TEXT("Class_Rogue"), TEXT("Class_Sailor"), TEXT("Class_Captain"),
		TEXT("Enemy_Undead_Wight"), TEXT("Enemy_Beastkin_Alpha"), TEXT("Enemy_Cultist_Warlock"), TEXT("Enemy_Barrow_Warden"),
		TEXT("Enemy_SkyPirate"), TEXT("Enemy_PirateGunner"), TEXT("Enemy_Smuggler"), TEXT("Enemy_AetherWraith"), TEXT("Enemy_Duelist"),
		TEXT("Enemy_PirateLord"),
		TEXT("Npc_Herald"), TEXT("Npc_Trader"), TEXT("Npc_Ferryman"), TEXT("Npc_Ferrywoman"), TEXT("Npc_Mayor"), TEXT("Npc_Harbormaster"),
		TEXT("Npc_Commodore"), TEXT("Npc_Alchemist"), TEXT("Npc_Shipwright"), TEXT("Npc_Chandler"), TEXT("Npc_Lamplighter"),
		TEXT("Npc_Cartographer"), TEXT("Npc_Innkeeper"), TEXT("Npc_Tollwarden"),
	};

	const TCHAR* const Races[] = { TEXT("Race_Human"), TEXT("Race_Dwarf"), TEXT("Race_Elf"), TEXT("Race_Halfling") };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsGearKitLooksTest, "ShadowGods.Art.GearKitCoversEveryLook", ShadowGodsGearKitTests::Flags)
bool FShadowGodsGearKitLooksTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGearKit;
	for (const TCHAR* Archetype : ShadowGodsGearKitTests::Archetypes)
	{
		const FGearLook* Look = FindLook(Archetype);
		if (!TestNotNull(FString::Printf(TEXT("%s has a kit look"), Archetype), Look))
		{
			continue;
		}
		const bool bQuinn = FCString::Strcmp(Look->Body, TEXT("Quinn")) == 0;
		TestTrue(FString::Printf(TEXT("%s: body is Manny or Quinn"), Archetype), bQuinn || FCString::Strcmp(Look->Body, TEXT("Manny")) == 0);
		TestTrue(FString::Printf(TEXT("%s: wears pieces"), Archetype), Look->NumItems > 0);
		for (int32 Index = 0; Index < Look->NumItems; ++Index)
		{
			const FGearLookItem& Item = Look->Items[Index];
			const FGearPiece* Piece = FindPiece(Item.Piece);
			if (!TestNotNull(FString::Printf(TEXT("%s: piece %s is in the table"), Archetype, Item.Piece), Piece))
			{
				continue;
			}
			const TArrayView<const FGearAttach> Entries = Attaches(*Piece, bQuinn);
			TestTrue(FString::Printf(TEXT("%s: %s attaches to the body"), Archetype, Item.Piece), Entries.Num() > 0);
			bool bSideFound = Item.Side == nullptr;
			for (const FGearAttach& Attach : Entries)
			{
				bSideFound |= Item.Side && FCString::Strcmp(Item.Side, Attach.Side) == 0;
			}
			TestTrue(FString::Printf(TEXT("%s: %s has side '%s'"), Archetype, Item.Piece, Item.Side ? Item.Side : TEXT("*")), bSideFound);
		}
		for (const TPair<FString, FString>& Garment : SplitPairs(Look->Garments))
		{
			TestFalse(FString::Printf(TEXT("%s: garment %s names a family"), Archetype, *Garment.Key), Garment.Value.IsEmpty());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShadowGodsGearKitAttachTest, "ShadowGods.Art.GearKitAttachDataIsSane", ShadowGodsGearKitTests::Flags)
bool FShadowGodsGearKitAttachTest::RunTest(const FString& Parameters)
{
	using namespace ShadowGodsGearKit;
	TestTrue(TEXT("The kit has pieces"), AllPieces().Num() > 0);
	for (const FGearPiece& Piece : AllPieces())
	{
		for (const bool bQuinn : { false, true })
		{
			for (const FGearAttach& Attach : Attaches(Piece, bQuinn))
			{
				const FString What = FString::Printf(TEXT("%s on %s (%s)"), Piece.Name, Attach.Bone, bQuinn ? TEXT("Quinn") : TEXT("Manny"));
				TestTrue(What + TEXT(": bone named"), FCString::Strlen(Attach.Bone) > 0);
				TestTrue(What + TEXT(": unit rotation"), FMath::IsNearlyEqual(Attach.Rotation.Size(), 1.f, 1e-3f));
				TestTrue(What + TEXT(": within reach of its bone"), Attach.Translation.Size() < 120.f);
				TestTrue(What + TEXT(": sane scale"), FMath::Abs(Attach.Scale.X) > 0.5f && FMath::Abs(Attach.Scale.Y) > 0.5f && FMath::Abs(Attach.Scale.Z) > 0.5f
					&& FMath::Abs(Attach.Scale.X) < 2.f && FMath::Abs(Attach.Scale.Y) < 2.f && FMath::Abs(Attach.Scale.Z) < 2.f);
			}
		}
	}
	for (const TCHAR* Race : ShadowGodsGearKitTests::Races)
	{
		for (const bool bQuinn : { false, true })
		{
			const FGearRaceHead* Head = FindRaceHead(Race, bQuinn);
			if (!TestNotNull(FString::Printf(TEXT("%s has a head"), Race), Head))
			{
				continue;
			}
			TestTrue(FString::Printf(TEXT("%s: head scale"), Race), Head->HeadScale > 0.6f && Head->HeadScale < 1.3f);
			for (const FString& Name : SplitList(Head->Pieces))
			{
				TestNotNull(FString::Printf(TEXT("%s: %s is in the table"), Race, *Name), FindPiece(Name));
			}
		}
	}
	return true;
}

#endif
